"""C1 click detector (spec 7.2) for the Milestone 6 rows: every continuous parameter, bypass, mix and effect type
change swept in 100 ms on the pads (G7 440 Hz), the synth (sine oscillator) and the linear effects (G2 440 Hz at
-6 dBFS). Rack add, remove and move are Milestone 7. Also the click half of S6 (voice steal) and the oscillator
level transitions -60 <-> -40 dB (ruling 3d).

Detector: the output through an 8th-order Butterworth high-pass at 4 kHz (four bilinear sections, prewarped at
4 kHz, Q = 1 / (2 sin((2k - 1) pi / 16))), peak after the first 0.3 s, against -80 dBFS. 48 kHz."""
import math
from pathlib import Path

import numpy as np

from lib.measure import Context, gen
from g2s import g2s   # tests/dsp/gen is on sys.path (lib.measure puts it there)
from lib.wavio import write_wav

FS, BLOCK, STEP = 48000, 64, 64          # parameter moves every 64 samples, 64-sample blocks
RAMP = int(0.1 * FS)                    # 100 ms sweep
HOLD = int(0.3 * FS)
SKIP = int(0.3 * FS)
LIMIT_DB = -80.0


def _hpf_ir(fc=4000.0, fs=FS, n=8192):
    """Impulse response of the 8th-order Butterworth high-pass (RBJ high-pass sections at the Butterworth Qs)."""
    x = np.zeros(n)
    x[0] = 1.0
    w0 = 2 * math.pi * fc / fs
    for k in range(1, 5):
        q = 1.0 / (2.0 * math.sin((2 * k - 1) * math.pi / 16))
        alpha = math.sin(w0) / (2 * q)
        c = math.cos(w0)
        b = np.array([(1 + c) / 2, -(1 + c), (1 + c) / 2])
        a = np.array([1 + alpha, -2 * c, 1 - alpha])
        b, a = b / a[0], a / a[0]
        y, x1, x2, y1, y2 = np.zeros(n), 0.0, 0.0, 0.0, 0.0
        for i in range(n):
            y[i] = b[0] * x[i] + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2
            x2, x1, y2, y1 = x1, x[i], y1, y[i]
        x = y
    return x


HPF = _hpf_ir()


def _hpf_check():
    h = np.abs(np.fft.rfft(HPF, 1 << 16))
    f = np.fft.rfftfreq(1 << 16, 1 / FS)
    at = lambda hz: 20 * math.log10(h[int(round(hz / f[1]))])
    return at(4000.0), at(440.0)


def _detect(y, skip=SKIP):
    """Peak (dBFS) of either channel through the high-pass, after `skip` samples."""
    worst = -np.inf
    for ch in range(y.shape[1]):
        n = len(y) + len(HPF)
        m = 1 << (n - 1).bit_length()
        z = np.fft.irfft(np.fft.rfft(y[:, ch].astype(np.float64), m) * np.fft.rfft(HPF, m), m)[:len(y)]
        worst = max(worst, float(np.max(np.abs(z[skip:]))))
    return 20 * math.log10(worst) if worst > 0 else -np.inf


def _ramp(pid, t0, v0, v1, normalised=True):
    steps = RAMP // STEP
    return [{"sample": t0 + k * STEP, "id": pid, "value": v0 + (v1 - v0) * k / steps, "normalised": normalised}
            for k in range(steps + 1)]


def _sweep_changes(pid, skip=SKIP):
    """min (held), up to max in 100 ms, hold, down to min in 100 ms, hold."""
    t1 = skip + HOLD
    t2 = t1 + RAMP + HOLD
    changes = [{"sample": 0, "id": pid, "value": 0.0, "normalised": True}]
    return changes + _ramp(pid, t1, 0.0, 1.0) + _ramp(pid, t2, 1.0, 0.0), t2 + RAMP + HOLD


def _switch_changes(pid, values, skip=SKIP):
    """A discrete parameter (bypass, mute, type, mode): one step every 400 ms, plain values."""
    t = skip + HOLD
    changes = []
    for v in values:
        changes.append({"sample": t, "id": pid, "value": v})
        t += int(0.4 * FS)
    return changes, t + HOLD


MOVED_DB = -60.0   # a row whose output never differs from its nothing-moves render by this much exercised nothing
_BASES = {}


def _render_y(ctx, name, base, changes, length, audio=None):
    scenario = dict(base, sampleRate=FS, blockSizes=[BLOCK], lengthSamples=length, paramChanges=changes)
    y, _ = ctx.render(name, scenario, audio)
    return y.astype(np.float64)


def _row(ctx, label, setup, base, changes, length, audio=None, skip=SKIP):
    """(label, peak dBFS after the high-pass, largest difference in dBFS from the same render with nothing moving,
    that nothing-moving render's own peak: the floor for Amendment 11's floor-limited rows, the floor's source).
    The nothing-moves render is made once per setup and length."""
    y = _render_y(ctx, f"C1_{label}".replace("/", "_"), base, changes, length, audio)
    key = (setup, length)
    if key not in _BASES:
        _BASES[key] = _render_y(ctx, f"C1_base_{setup}_{length}", base, [], length, audio)
    moved = float(np.max(np.abs(y - _BASES[key])))
    return (label, _detect(y, skip), 20 * math.log10(moved) if moved > 0 else -np.inf, _detect(_BASES[key], skip),
            "nothing-moving render of the setup")


def _baseline(ctx, setup, base, length, audio=None, skip=SKIP):
    """The setup with nothing moving: what the detector reads from the steady signal (and any retriggers) alone."""
    key = (setup, length)
    if key not in _BASES:
        _BASES[key] = _render_y(ctx, f"C1_base_{setup}_{length}", base, [], length, audio)
    return (f"{setup} (nothing moves)", _detect(_BASES[key], skip), None, None, None)


NOTE_OFF_READ = {"synth1_release"}   # spec 3.2: release is read at note-off; every other note-on parameter at note-on


def _values_at_notes(changes, midi, pid):
    """The value each note event reads during the sweep (Amendment 12): dsp_render applies a block's parameter
    changes before its MIDI, so an event at sample t reads the last change whose block is not after t's block."""
    on = pid not in NOTE_OFF_READ
    out = []
    for e in midi:
        if e.get("on", True) != on:
            continue
        due = [c for c in changes if c["sample"] // BLOCK <= e["sample"] // BLOCK]
        out.append(round(max(due, key=lambda c: c["sample"])["value"], 9))
    return sorted(set(out))


# Amendment 12 / fix round 5: retriggered notes are spaced so each starts after the previous one has fully finished.
# Then the swept render and the held renders have the same (silent) history behind every note, and a row measures
# only its knob. The spacing is the longest a note can sound in the sweep, plus a margin:
#   pads:  the whole 10 s G7 sample (spec 3.1, line 322: decay 10000 ms = whole sample; 2 voices, no note-off)
#   synth: note-off 60 ms after note-on + the longest release, 10000 ms (spec 3.2, line 364)
NOTE_MARGIN = int(0.1 * FS)              # 100 ms after a note's last sample, before the next note-on
PAD_NOTE_SPACING = int(10.0 * FS) + NOTE_MARGIN
SYNTH_NOTE_HOLD = int(0.06 * FS)
SYNTH_NOTE_SPACING = SYNTH_NOTE_HOLD + int(10.0 * FS) + NOTE_MARGIN


def _note_sweep(pid, every):
    """Four notes, `every` apart: note 0 (inside the detector's skip), note 1 at 0, ramp up 0 -> 1 starting on
    note 1's note-on, note 2 at 1, ramp down starting on note 2's note-on, note 3 at 0. A ramp starting on a
    note-on sample leaves that note reading the old value (the first ramp step is the old value)."""
    changes = [{"sample": 0, "id": pid, "value": 0.0, "normalised": True}]
    return changes + _ramp(pid, every, 0.0, 1.0) + _ramp(pid, 2 * every, 1.0, 0.0), 4 * every


def _silence_before_notes(y, midi, window=int(0.01 * FS)):
    """Largest |output| in the 10 ms before each later note-on: 0 when every note finished before the next."""
    ons = [e["sample"] for e in midi if e.get("on", True) and e["sample"] > 0]
    return max(float(np.max(np.abs(y[t - window:t]))) for t in ons)


def _note_on_row(ctx, pid, setup, base):
    """A note-on parameter swept on retriggered notes. Amendments 11 and 12: its floor is the same notes with
    nothing moving, the worst over the values at which a note actually starts during the sweep (note-off for
    release), each held from sample 0."""
    changes, length = _note_sweep(pid, base["every"])
    base = {k: v for k, v in base.items() if k != "every"}
    label, peak, moved, _, _ = _row(ctx, f"{pid} (retriggered)", setup, base, changes, length)
    starts = _values_at_notes(changes, base["midi"], pid)
    held = [(_render_y(ctx, f"C1_held_{pid}_{k}", base, [{"sample": 0, "id": pid, "value": v, "normalised": True}],
                       length), v) for k, v in enumerate(starts)]
    floor, at = max((_detect(y), v) for y, v in held)
    # The held renders include the row's longest notes (value 1.0, or the longest release read), so they show
    # whether every note finished before the next one started.
    gap = max(_silence_before_notes(y, base["midi"]) for y, _ in held)
    event = "note-off" if pid in NOTE_OFF_READ else "note-on"
    used = ",".join(f"{v:.3f}" for v in starts)
    return (label, peak, moved, floor, f"worst of the {len(starts)} {event} values held, at {at:.3f} (values: {used}; "
                                       f"peak in the 10 ms before each note {gap:.1e})")


def _retriggers(note, length, every=int(0.1 * FS), hold=None):
    """A note-on every 100 ms from t=0 (and a note-off `hold` samples after each, if given): note-on parameters
    (spec 3.1, 3.2: read at note-on or note-off) only act on new notes."""
    midi = []
    for t in range(0, length, every):
        midi.append({"sample": t, "note": note, "velocity": 100})
        if hold is not None and t + hold < length:
            midi.append({"sample": t + hold, "note": note, "velocity": 0, "on": False})
    return midi


# ---------------------------------------------------------------- pads
PAD_CONTINUOUS = ["pad1_level", "pad1_pan", "pad1_pitch", "pad1_cutoff", "pad1_resonance", "pads_level"]
PAD_NOTE_ON = ["pad1_start", "pad1_attack", "pad1_decay"]   # spec 3.1 table: "note-on"
PAD_SWITCHES = {"pad1_mute": [1, 0, 1, 0], "pads_lofi": [1, 0, 1, 0]}


def _pads(ctx):
    path = ctx.workdir / "C1_G7_440.wav"
    write_wav(path, gen.sine(440, -6, 10, FS).astype(np.float32), FS)   # G7 440 Hz
    held = {"device": "pads", "samples": {"1": str(path)}, "midi": [{"sample": 0, "note": 36, "velocity": 127}]}
    _, length = _sweep_changes("pad1_level")
    rows = [_baseline(ctx, "pads", held, length)]
    for pid in PAD_CONTINUOUS:
        changes, length = _sweep_changes(pid)
        rows.append(_row(ctx, pid, "pads", held, changes, length))
    _, length = _note_sweep("pad1_start", PAD_NOTE_SPACING)
    retrig = dict(held, midi=_retriggers(36, length, every=PAD_NOTE_SPACING), every=PAD_NOTE_SPACING)
    rows.append(_baseline(ctx, "pads_retrig", {k: v for k, v in retrig.items() if k != "every"}, length))
    rows += [_note_on_row(ctx, pid, "pads_retrig", retrig) for pid in PAD_NOTE_ON]
    for pid, values in PAD_SWITCHES.items():
        changes, length = _switch_changes(pid, values)
        rows.append(_row(ctx, pid, "pads", held, changes, length))
    return rows


# ---------------------------------------------------------------- synth
SINE = {"synth1_osc1_wave": 2, "synth1_osc2_wave": 2, "synth1_sustain": 1.0, "synth1_attack": 1.0}
SYNTH_CONTINUOUS = ["synth1_osc1_detune", "synth1_osc1_level", "synth1_osc2_detune", "synth1_osc2_level",
                    "synth1_cutoff", "synth1_level"]
SYNTH_NOTE_ON = ["synth1_attack", "synth1_decay", "synth1_sustain", "synth1_release"]   # spec 3.2: note-on / note-off


def _synth(ctx):
    held = {"device": "synth", "deviceIndex": 1, "params": SINE, "midi": [{"sample": 0, "note": 69, "velocity": 100}]}
    _, length = _sweep_changes("synth1_level")
    rows = [_baseline(ctx, "synth", held, length)]
    osc2 = dict(held, params={**SINE, "synth1_osc2_level": -6.0})   # osc 2 is off (-60 dB) by default (spec 3.2)
    rows.append(_baseline(ctx, "synth_osc2", osc2, length))
    for pid in SYNTH_CONTINUOUS:
        changes, length = _sweep_changes(pid)
        setup, b = ("synth_osc2", osc2) if pid == "synth1_osc2_detune" else ("synth", held)
        rows.append(_row(ctx, pid if b is held else f"{pid} (osc2 at -6 dB)", setup, b, changes, length))
    # Envelope values act on new notes only: notes SYNTH_NOTE_SPACING apart, released after 60 ms, sustain 0.5 so
    # decay shows.
    _, length = _note_sweep("synth1_attack", SYNTH_NOTE_SPACING)
    retrig = dict(held, params={**SINE, "synth1_sustain": 0.5}, every=SYNTH_NOTE_SPACING,
                  midi=_retriggers(69, length, every=SYNTH_NOTE_SPACING, hold=SYNTH_NOTE_HOLD))
    rows.append(_baseline(ctx, "synth_retrig", {k: v for k, v in retrig.items() if k != "every"}, length))
    rows += [_note_on_row(ctx, pid, "synth_retrig", retrig) for pid in SYNTH_NOTE_ON]
    # Resonance with the cutoff at 1 kHz, where it can ring (spec 3.2).
    reso = dict(held, params={**SINE, "synth1_cutoff": 1000})
    changes, length = _sweep_changes("synth1_resonance")
    rows.append(_row(ctx, "synth1_resonance@1k", "synth_1k", reso, changes, length))
    changes, length = _switch_changes("synth1_filter", [1, 2, 0, 2, 1, 0])
    rows.append(_row(ctx, "synth1_filter", "synth", held, changes, length))
    # Ruling 3d: oscillator level -60 <-> -40 dB in 100 ms, both oscillators (osc 2 starts off at -60).
    for osc in (1, 2):
        pid = f"synth1_osc{osc}_level"
        t1, t2 = SKIP + HOLD, SKIP + 2 * HOLD + RAMP
        changes = [{"sample": 0, "id": pid, "value": -60.0}] + _ramp(pid, t1, -60.0, -40.0, False) + _ramp(pid, t2, -40.0, -60.0, False)
        rows.append(_row(ctx, f"{pid}-60<->-40", "synth", held, changes, t2 + RAMP + HOLD))
    return rows


def _steal(ctx):
    """S6's click half: 8 held sine notes, a 9th steals a voice. C1 detector over the steal (floor: the same 9th
    note started on a free voice, 7 held); step rule:
    max |dy| in the 10 ms around the steal <= max |dy| in the 100 ms before it."""
    notes = [48, 52, 55, 59, 60, 64, 67, 71]
    t9 = int(0.6 * FS)
    midi = [{"sample": int(0.1 * FS), "note": n, "velocity": 100} for n in notes] + [{"sample": t9, "note": 74, "velocity": 100}]
    scenario = {"device": "synthvoices", "deviceIndex": 1, "params": {**SINE, "synth1_osc1_level": -18.0},
                "sampleRate": FS, "blockSizes": [BLOCK], "lengthSamples": int(1.0 * FS), "midi": midi}
    y, _ = ctx.render("C1_steal", scenario)
    y = y.astype(np.float64)
    free = midi[:len(notes) - 1] + midi[-1:]   # Amendment 11 floor: the same 9th note on a free voice (7 held)
    held, _ = ctx.render("C1_steal_free_voice", dict(scenario, midi=free))
    d = np.abs(np.diff(y[:, 0]))
    around = float(np.max(d[t9 - int(0.005 * FS):t9 + int(0.005 * FS)]))
    before = float(np.max(d[t9 - int(0.1 * FS):t9 - int(0.005 * FS)]))
    return _detect(y), around, before, _detect(held.astype(np.float64))


# ---------------------------------------------------------------- linear effects
LINEAR = {0: "EQ", 2: "Delay", 3: "Reverb", 4: "Chorus", 5: "Phaser"}
FX_SETTLE = 3 * FS   # the delayed and reverberated copies of the input's first sample have died away (> 70 dB)
DB12, DBM12 = (12 + 18) / 36, (-12 + 18) / 36   # EQ gains, -18 ... +18 dB linear (spec 3.3.1)
# Setups that make every swept value audible: EQ bands at +12 / -12 / +12 dB, so each frequency moves the response
# at 440 Hz; the delay in free time (p4 = 0), where p1 sets the time (spec 3.3.3).
FX_SETUP = {0: {"fx1_p1": DB12, "fx1_p3": DBM12, "fx1_p5": DB12}, 2: {"fx1_p4": 0.0}}
FX_USED = {0: 6, 2: 5, 3: 4, 4: 4, 5: 4}   # p-values with a meaning; the rest are "Unused" (spec 405, 421, 435, 448)


def _fx(ctx):
    x = gen.sine(440, -6, 8, FS)
    audio = np.stack([x, x], axis=1).astype(np.float32)
    left = g2s(8, FS).astype(np.float32)
    rows = []
    for kind, name in LINEAR.items():
        base = {"device": "fx", "deviceIndex": 1, "hostClock": {"bpm": 92.0},
                "params": {"fx1_type": kind, "fx1_mix": 100.0, **FX_SETUP.get(kind, {})}}
        _, length = _sweep_changes("fx1_mix", FX_SETTLE)
        rows.append(_baseline(ctx, name, base, length, audio[:length], FX_SETTLE))
        for pid in [f"fx1_p{i}" for i in range(1, FX_USED[kind] + 1)] + ["fx1_mix"]:
            changes, length = _sweep_changes(pid, FX_SETTLE)
            if (kind, pid) == (2, "fx1_p5"):   # ping-pong only shows on a non-mono input: G2S (Amendment 11)
                rows.append(_baseline(ctx, "Delay_G2S", base, length, left[:length], FX_SETTLE))
                rows.append(_row(ctx, "Delay/fx1_p5 (G2S)", "Delay_G2S", base, changes, length, left[:length], FX_SETTLE))
                continue
            rows.append(_row(ctx, f"{name}/{pid}", name, base, changes, length, audio[:length], FX_SETTLE))
        changes, length = _switch_changes("fx1_bypass", [1, 0, 1, 0], FX_SETTLE)
        rows.append(_row(ctx, f"{name}/bypass", name, base, changes, length, audio[:length], FX_SETTLE))
    base = {"device": "fx", "deviceIndex": 1, "hostClock": {"bpm": 92.0}, "params": {"fx1_type": 0, "fx1_mix": 100.0}}
    changes, length = _switch_changes("fx1_type", [2, 3, 4, 5, 0], FX_SETTLE)
    rows.append(_row(ctx, "type EQ>Delay>Reverb>Chorus>Phaser>EQ", "type", base, changes, length, audio[:length], FX_SETTLE))
    return rows + _type_walk(ctx, base, audio)


KIND_NAMES = {0: "EQ", 1: "Compressor", 2: "Delay", 3: "Reverb", 4: "Chorus", 5: "Phaser", 6: "Drive", 7: "Limiter"}
WALK = [1, 2, 3, 4, 5, 6, 7, 0]   # from EQ through every kind and back (entry criterion 4)
EXEMPT_KINDS = {1, 6, 7}          # spec 7.2 C1: "Drive, compressor and both limiters are exempt (they make harmonics)"


def _windows_db(y, windows):
    """Peak (dBFS) of either channel through the high-pass, filtered over the whole render, within each window."""
    worst = [-np.inf] * len(windows)
    for ch in range(y.shape[1]):
        n = len(y) + len(HPF)
        m = 1 << (n - 1).bit_length()
        z = np.abs(np.fft.irfft(np.fft.rfft(y[:, ch].astype(np.float64), m) * np.fft.rfft(HPF, m), m)[:len(y)])
        for i, (a, b) in enumerate(windows):
            worst[i] = max(worst[i], float(np.max(z[a:b])))
    return [20 * math.log10(w) if w > 0 else -np.inf for w in worst]


def _type_walk(ctx, base, audio):
    """Entry criterion 4: the type row over all eight kinds, one render, read per switch (the 400 ms from one switch to
    the next). A switch between two linear kinds keeps -80 dBFS. A switch to or from an exempt kind is reported, not
    graded (spec C1), with the louder of the two kinds' own nothing-moving levels beside it for the owner."""
    changes, length = _switch_changes("fx1_type", WALK, FX_SETTLE)
    y = _render_y(ctx, "C1_type_walk", base, changes, length, audio[:length])
    moved = float(np.max(np.abs(y - _render_y(ctx, "C1_type_walk_base", base, [], length, audio[:length]))))
    moved_db = 20 * math.log10(moved) if moved > 0 else -np.inf
    starts = [c["sample"] for c in changes] + [length]
    levels = _windows_db(y, list(zip(starts[:-1], starts[1:])))
    rows, before = [], 0
    for kind, db in zip(WALK, levels):
        label = f"type walk {KIND_NAMES[before]}>{KIND_NAMES[kind]}"
        if before in EXEMPT_KINDS or kind in EXEMPT_KINDS:
            steady = max(_kind_steady(ctx, k, audio) for k in (before, kind))
            label += f" (exempt kind; own steady level {steady:.1f})"
        rows.append((label, db, moved_db, None, None))
        before = kind
    return rows


def _kind_steady(ctx, kind, audio):
    b = {"device": "fx", "deviceIndex": 1, "hostClock": {"bpm": 92.0}, "params": {"fx1_type": kind, "fx1_mix": 100.0}}
    _, length = _sweep_changes("fx1_mix", FX_SETTLE)
    return _baseline(ctx, f"walk_{KIND_NAMES[kind]}", b, length, audio[:length], FX_SETTLE)[1]


# Amendment 11 (docs/dsp-spec.md): by-design rows are graded against a guard instead of -80 dBFS.
# Floor-limited rows: the synth's ladder-saturation floor (decision 8) and note onsets on retriggered rows; they
# may not exceed their own nothing-moving render, from the same run, by more than 1 dB. For note events that is the
# same event with nothing moving (Amendment 12): a note-on parameter's worst held value among those notes read during
# the sweep, a steal's new note on a free voice. The synth and synth_osc2 baselines are the floor of the ladder-floor
# rows, so they are not graded against -80 themselves.
# The pads_retrig and synth_retrig baselines are no longer any row's floor. They are retriggered note onsets with nothing
# moving: Amendment 11 puts note onsets under the floor rule, and a render is trivially within 1 dB of itself, while
# -80 would fail them for the onsets alone. So they are printed as onset references and not graded.
FLOOR_ROWS = {"synth1_osc1_detune", "synth1_cutoff", "synth1_filter", "synth1_osc2_level-60<->-40",
              "synth1_osc2_detune (osc2 at -6 dB)", "synth voice steal"}
FLOOR_BASES = {"synth (nothing moves)", "synth_osc2 (nothing moves)"}
ONSET_BASES = {"pads_retrig (nothing moves)", "synth_retrig (nothing moves)"}
# Sweep rows: no more than 1 dB above the level recorded on 2026-12-13 (c1_recorded.txt).
RECORDED = {row: float(db) for row, db in (line.split("\t") for line in
            (Path(__file__).with_name("c1_recorded.txt").read_text().splitlines()) if line and not line.startswith("#"))}
GUARD_DB = 1.0


def _grade(label, peak, moved, floor, source=None):
    """(rule, verdict). Every row not named by Amendment 11 keeps -80 dBFS; a row that moved nothing is INERT."""
    if label in FLOOR_BASES:
        return "floor reference (Amendment 11: reported, not graded)", "ref"
    if label in ONSET_BASES:
        return "note-onset reference (Amendment 11: reported, not graded)", "ref"
    if "(exempt kind;" in label:
        return "exempt kind (spec C1: reported, not graded)", "ref"
    if moved is not None and not moved >= MOVED_DB:
        return "moves output >= -60 dB", "INERT"
    if label in RECORDED:
        rule, limit = f"recorded {RECORDED[label]:.1f}+1", RECORDED[label] + GUARD_DB
    elif label in FLOOR_ROWS or label.endswith("(retriggered)"):
        rule, limit = f"floor {floor:.1f}+1 from {source}", floor + GUARD_DB
    else:
        rule, limit = f"{LIMIT_DB:.0f}", LIMIT_DB
    return rule, "pass" if peak <= limit else "FAIL"


def c1(ctx: Context):
    _BASES.clear()
    at_fc, at_440 = _hpf_check()
    rows = _pads(ctx) + _synth(ctx) + _fx(ctx)
    steal_db, around, before, steal_floor = _steal(ctx)
    rows.append(("synth voice steal", steal_db, 0.0, steal_floor, "the same 9th note on a free voice (7 held)"))
    graded = [(n, v, m, *_grade(n, v, m, f, src)) for n, v, m, f, src in rows]
    count = lambda k: sum(r[4] == k for r in graded)
    step_ok = around <= before
    shown = " | ".join(f"{n}={v:.1f}" + ("" if m is None else f"(moved {m:.0f})") + f"[{rule}] {verdict}"
                       for n, v, m, rule, verdict in graded)
    unused = "; unused per spec, not swept: Delay p6, Reverb/Chorus/Phaser p5-p6"
    text = (f"hpf|H(4k)|={at_fc:.2f}dB |H(440)|={at_440:.1f}dB; steal step {around:.4f} vs before {before:.4f}; "
            f"{count('FAIL')} FAIL, {count('INERT')} INERT, {count('pass')} pass, {count('ref')} references (not graded)"
            f"{unused}; " + shown)
    return (text, not count("FAIL") and not count("INERT") and step_ok and abs(at_fc + 3.01) < 0.05,
            "peak after HPF 4 kHz <= -80 dBFS, or Amendment 11's guard (own nothing-moving floor + 1 dB; level "
            "recorded 2026-12-13 + 1 dB); every row moves its output by >= -60 dB; steal step <= prior 100 ms")


CLICK_MEASUREMENTS = {"C1": c1}
