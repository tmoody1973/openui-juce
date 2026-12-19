"""Whole-processor rows (spec 7.2): X1 block-size invariance, X2 rate switch, X3 chaos, R2 state round trip, and the
G10 allocation row (spec 6). The engine runs with every device active: the factory kit on all 16 pads, synths 1-3,
the master, the input, and the eight effect slots, one of each kind, routed by rack level 2 (spec 2.4: default
positions and Auto inputs chain synth 3 -> Fx 1 ... Fx 8 -> master), so G10's channel-4 chords flow through all eight
kinds (entry criterion 3). X2 and R2 carry the same eight kinds (R2 with synth 3 off, so the restored active set
is not everything)."""
import os
import random
from pathlib import Path

import numpy as np

from lib.fx_measure import DELAY, DELAY_FREE
from lib.master_measure import l_lim
from lib.measure import Blocked, Context, gen
from lib.pads_measure import _band_gain_db, _sweep_reference

KIT = Path(__file__).resolve().parents[3] / "samples" / "factory" / "kit"
KIT_ORDER = ["kick_deep", "kick_punch", "snare_body", "snare_crack", "clap", "rim", "hat_closed", "hat_pedal",
             "hat_open", "crash", "ride", "tom_low", "tom_mid", "tom_high", "cowbell", "blip"]
ALL_DEVICES = ["pads", "synth1", "synth2", "synth3"] + [f"fx{n}" for n in range(1, 9)] + ["master", "input"]
PRIMES = [1, 3, 7, 13, 37, 113, 257, 512]
ROUTED_KINDS = {f"fx{n}_type": n - 1 for n in range(1, 9)}   # EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive, Limiter


def _stereo(x):
    x = np.asarray(x, np.float32)
    return np.stack([x, x], axis=1)


def _engine_scenario(fs, length, midi, blocks, extra=None):
    s = {"sampleRate": fs, "blockSizes": blocks, "lengthSamples": length, "device": "engine", "deviceIndex": 2,
         "active": ALL_DEVICES, "samples": {str(i + 1): str(KIT / f"{n}.wav") for i, n in enumerate(KIT_ORDER)},
         "patterns": {"7": [100, 0] * 8}, "params": {"seq_play": 1, "seq_swing": 58, **ROUTED_KINDS},
         "midi": midi}
    s.update(extra or {})
    return s


def _g10(fs):
    g = gen.g10_midi(fs)
    return _stereo(gen.g10_mix(fs)), g["midi"], g["lengthSamples"]


def _random_primes(count=4000, seed=13):
    r = random.Random(seed)
    return [r.choice(PRIMES) for _ in range(count)]


# ---------------------------------------------------------------- X1
def x1(ctx: Context):
    audio, midi, n = _g10(48000)
    a, _ = ctx.render("X1_4096", _engine_scenario(48000, n, midi, [4096]), audio)
    b, _ = ctx.render("X1_primes", _engine_scenario(48000, n, midi, _random_primes()), audio)
    diff = float(np.max(np.abs(a.astype(np.float64) - b.astype(np.float64))))
    peak = float(np.max(np.abs(a)))
    db = 20 * np.log10(diff) if diff > 0 else -np.inf
    return f"max_diff={diff:.3e} ({db:.1f} dBFS; output peak {peak:.3f})", diff <= 1e-6, "<= 1e-6 (-120 dBFS)"


# ---------------------------------------------------------------- X2
CHAIN = (48000, 96000, 44100)


def _x2_engine(ctx):
    """G10 at each rate in turn, one stream, prepare() again at each boundary (as a host does)."""
    parts, midi, switches, start = [], [], [], 0
    for i, fs in enumerate(CHAIN):
        audio, m, n = _g10(fs)
        parts.append(audio)
        midi += [dict(e, sample=e["sample"] + start) for e in m if e["sample"] < n]
        if i:
            switches.append({"sample": start, "sampleRate": fs})
        start += n
    scenario = _engine_scenario(CHAIN[0], start, midi, [512], {"rateSwitches": switches})
    y, report = ctx.render("X2_engine", scenario, np.concatenate(parts))
    bad = int(np.count_nonzero(~np.isfinite(y)))
    lat = report["latencyAfterSwitch"]
    # Spec 2.4 / 3.3.7: L = L_lim + L_os for the one Drive slot on the path (Fx 7), L_os read from the oversampler
    # at that rate (a Drive slot rendered alone reports it).
    want = [l_lim(fs) + _l_os(ctx, fs) for fs in CHAIN[1:]]
    ok = bad == 0 and lat == want
    return f"engine: nonfinite={bad} latency_after_switch={lat}(want {want})", ok


def _switch_render(ctx, name, base, fs, stage_audio, second_audio, extra):
    """The spec's chain up to fs (48 -> 96 -> 44.1 kHz): 1 s at each earlier rate (stage_audio(rate), or silence when
    it is None), prepare() at each boundary, then the stimulus at fs. Returns the post-switch part, the report and
    the sample of the last switch."""
    stages = CHAIN[:CHAIN.index(fs)]
    parts = [np.zeros((r, 2)) if stage_audio is None else stage_audio(r) for r in stages]
    starts = np.cumsum([0] + [len(x) for x in parts])
    last = int(starts[-1])
    switches = [{"sample": int(s), "sampleRate": r} for s, r in zip(starts[1:], list(stages[1:]) + [fs])]
    scenario = dict(base, sampleRate=CHAIN[0], blockSizes=[512], lengthSamples=last + len(second_audio),
                    rateSwitches=switches, **extra(last))
    audio = np.concatenate(parts + [second_audio]).astype(np.float32)
    y, report = ctx.render(name, scenario, audio)
    return y[last:].astype(np.float64), report


def _l_os(ctx, fs):
    """The Drive slot's reported latency at `fs` (spec 3.3.7: getLatencyInSamples() read at prepare)."""
    scenario = {"sampleRate": fs, "blockSizes": [512], "lengthSamples": 512, "device": "fx", "deviceIndex": 1,
                "params": {"fx1_type": 6}}
    _, rep = ctx.render(f"X2_Los_{fs}", scenario, np.zeros((512, 2), np.float32))
    return rep["latencySamples"]


def _g10_second(rate):
    return _stereo(gen.g10_mix(rate))[:rate]


def _x2_p8(ctx, fs):
    """P8 after a switch: the pad plays G1 at 48 kHz for 1 s, then the switch, G1 at the new rate swapped in, hit."""
    sweep48, _ = _sweep_reference(CHAIN[0])
    sweep, ref = _sweep_reference(fs)
    p48, pr = ctx.workdir / f"X2_P8_{fs}_48.wav", ctx.workdir / f"X2_P8_{fs}_r.wav"
    from lib.wavio import write_wav
    write_wav(p48, sweep48.astype(np.float32), CHAIN[0])
    write_wav(pr, sweep.astype(np.float32), fs)
    rows, ok = [], True
    for fc in (100, 1000, 5000):
        second = int(10.3 * fs)
        base = {"device": "pads", "params": {"pad1_cutoff": fc}, "samples": {"1": str(p48)}}
        extra = lambda at: {"swaps": [{"sample": at, "pad": 1, "path": str(pr)}],
                            "midi": [{"sample": 0, "note": 36, "velocity": 127}, {"sample": at, "note": 36, "velocity": 127}]}
        y, _ = _switch_render(ctx, f"X2_P8_{fs}_{fc}", base, fs, None, np.zeros((second, 2)), extra)
        g = _band_gain_db(y[:, 0], ref, fs, fc, 0.05)
        ok &= abs(g + 3.01) <= 0.1
        rows.append(f"P8@{fs / 1000:g}k/{fc}Hz={g:+.3f}")
    return rows, ok


def _x2_e4(ctx, fs):
    params = {"fx1_type": DELAY, "fx1_mix": 100.0, **{f"fx1_p{i}": float(v) for i, v in {**DELAY_FREE, 2: 0.0}.items()}}
    base = {"device": "fx", "deviceIndex": 1, "params": params, "hostClock": {"bpm": 92.0}}
    y, _ = _switch_render(ctx, f"X2_E4_{fs}", base, fs, _g10_second, _stereo(gen.impulse(1, fs)), lambda at: {})
    pos, want = int(np.argmax(np.abs(y[:, 0]))), round(0.375 * fs)
    return [f"E4@{fs / 1000:g}k={pos}(want {want})"], abs(pos - want) <= 1


def _x2_m3(ctx, fs):
    rows, ok = [], True
    for on in (1, 0):
        base = {"device": "master", "params": {"master_limiter": on}}
        y, rep = _switch_render(ctx, f"X2_M3_{fs}_{on}", base, fs, _g10_second, _stereo(gen.impulse(0.1, fs)),
                                lambda at: {})
        at, want, lat = int(np.argmax(np.abs(y[:, 0]))), l_lim(fs), rep["latencyAfterSwitch"]
        ok &= at == want and lat == [l_lim(r) for r in CHAIN[1:CHAIN.index(fs) + 1]]
        rows.append(f"M3@{fs / 1000:g}k/{'on' if on else 'off'}={at}(rep {lat})")
    return rows, ok


def x2(ctx: Context):
    text, ok = _x2_engine(ctx)
    rows = [text]
    for fs in CHAIN[1:]:
        for part in (_x2_p8, _x2_e4, _x2_m3):
            r, good = part(ctx, fs)
            rows += r
            ok &= good
    return " ".join(rows), ok, "engine finite, latency = L_lim + L_os(new rate); P8 at fc -3.01 +- 0.1 dB; E4 375 ms +- 1; M3 = L_lim"


# ---------------------------------------------------------------- X3
G9_IMPULSE_S = 10.0


def _g9(fs):
    return np.concatenate([gen.silence(10, fs), gen.impulse_tail(fs)])


FX_KINDS = {0: "EQ", 1: "Compressor", 2: "Delay", 3: "Reverb", 4: "Chorus", 5: "Phaser", 6: "Drive", 7: "Limiter"}


def _x3_cases():
    """(name, scenario base, prefixes). Effect slots keep their kind and stay engaged; everything else goes to the end."""
    hit = [{"sample": int(G9_IMPULSE_S * 48000), "note": 36, "velocity": 127},
           {"sample": int(G9_IMPULSE_S * 48000), "channel": 1, "note": 69, "velocity": 127},
           {"sample": int(G9_IMPULSE_S * 48000) + 4800, "channel": 1, "note": 69, "velocity": 0, "on": False}]
    cases = [("pads", {"device": "pads", "samples": {"1": str(KIT / "kick_deep.wav")}, "midi": hit[:1]}, ["pad", "pads_", "seq_"]),
             ("synth", {"device": "synth", "deviceIndex": 1, "midi": hit[1:]}, ["synth1_"]),
             ("master", {"device": "master"}, ["master_"])]
    for kind, name in FX_KINDS.items():
        cases.append((f"fx_{name}", {"device": "fx", "deviceIndex": 1, "hostClock": {"bpm": 92.0},
                                     "params": {"fx1_type": kind, "fx1_bypass": 0}}, ["fx1_"]))
    return cases


# Amendment 10: the largest gain each device is designed to apply, in dB; X3 allows that plus 0.1 dB on G9's
# full-scale impulse. Summed over the device's gain stages at their maxima (docs/dsp-spec.md line numbers);
# a feedback loop counts as its steady-state gain 1 / (1 - fb_max), a resonant filter as its peak Q.
_DB = lambda x: 20 * np.log10(x)
X3_DESIGNED_GAIN_DB = {
    "pads": 6 + 6 + _DB(10),                        # pad level +6 (285), pads_level +6 (294), Q 10 peak (292)
    "synth": 6 + _DB(2) - 12 + _DB(8),              # synth level +6 (336); 2 osc at 0 dB (328), x0.25, 8 voices (305)
    "master": 6,                                     # master_volume +6 (552); the limiter only lowers (538)
    "fx_EQ": 18 * 3,                                 # three bands, +18 each, in series (367, 369, 371)
    "fx_Compressor": 24,                             # make-up +24 (387); the amendment's own example
    "fx_Delay": _DB(1 / (1 - 0.95)),                 # feedback 95 % (401)
    "fx_Reverb": 0,                                  # no gain stage (3.3.4); the mixer is linear (355)
    "fx_Chorus": _DB(1 / (1 - 0.95)),                # feedback 0.95 (434)
    "fx_Phaser": _DB(1 / (1 - 0.95)),                # feedback 0.95 (447)
    "fx_Drive": 36 + 6,                              # drive +36 (460), trim +6 (462)
    "fx_Limiter": 3.75 + 24,                         # make-up 3.75 - threshold, threshold >= -24 (471, 476)
}


# Amendment 11: designed self-oscillation (the synth's ladder at maximum resonance) is a sustained tone, allowed when
# its last-second RMS stays within 0.5 dB of the first second's. Every other case keeps Amendment 10's rule.
X3_SELF_OSCILLATION = {("synth", 1.0)}
X3_STEADY_DB = 0.5


def _x3_check(y, fs, name, value):
    finite = np.isfinite(y)
    bad = int(np.count_nonzero(~finite))
    y = np.where(finite, y, 0.0).astype(np.float64)
    first = y[int(G9_IMPULSE_S * fs):int((G9_IMPULSE_S + 1) * fs)]
    last = y[-fs:]
    rms = lambda v: float(np.sqrt(np.mean(v ** 2)))
    peak = float(np.max(np.abs(y)))
    r_first, r_last = rms(first), rms(last)
    if (name, value) in X3_SELF_OSCILLATION:
        steady = r_first > 0 and r_last > 0 and abs(_DB(r_last / r_first)) <= X3_STEADY_DB
    else:
        steady = r_last <= r_first
    bounded = peak <= 10 ** ((X3_DESIGNED_GAIN_DB[name] + 0.1) / 20) and steady
    return bad, peak, r_first, r_last, bounded


def _x3_cpu(ctx):
    """Engine, every device active, G9 vs G5 of the same length, thread CPU seconds, best of three each."""
    fs = 48000
    g9 = _stereo(_g9(fs))
    g5 = _stereo(gen.pink_noise(len(g9) / fs, fs))[:len(g9)]
    best = {}
    for tag, audio in (("G9", g9), ("G5", g5)):
        times = []
        for k in range(3):
            _, rep = ctx.render(f"X3_cpu_{tag}_{k}", _engine_scenario(fs, len(audio), [], [512]), audio)
            times.append(rep["processCpuSeconds"])
        best[tag] = min(times)
    return best["G9"] / best["G5"], best


def x3(ctx: Context):
    fs, rows, ok = 48000, [], True
    g9 = _stereo(_g9(fs))
    for name, base, prefixes in _x3_cases():
        for value in (0.0, 1.0):
            scenario = dict(base, sampleRate=fs, blockSizes=[512], lengthSamples=len(g9),
                            allParams={"prefixes": prefixes, "normalised": value})
            y, _ = ctx.render(f"X3_{name}_{int(value)}", scenario, g9)
            bad, peak, r_first, r_last, bounded = _x3_check(y, fs, name, value)
            good = bad == 0 and bounded
            ok &= good
            rows.append(f"{name}/{'max' if value else 'min'}:nonfinite={bad},peak={_DB(max(peak, 1e-30)):.2f}dBFS"
                        f"(<={X3_DESIGNED_GAIN_DB[name] + 0.1:.2f}),"
                        f"rms1s={r_first:.3g},rmsLast={r_last:.3g}"
                        + (f"(last/first {_DB(r_last / r_first):+.2f} dB, within +-{X3_STEADY_DB})"
                           if (name, value) in X3_SELF_OSCILLATION and r_first > 0 and r_last > 0 else "")
                        + ("" if good else "!"))
    ratio, best = _x3_cpu(ctx)
    # The CPU bound runs locally; CI's shared macOS runner sets OPENUI_SKIP_CPU_RATIO=1 and only logs the ratio
    # (owner's ruling, December 19, 2026). The sound checks above are enforced everywhere.
    cpu_skipped = os.environ.get("OPENUI_SKIP_CPU_RATIO") == "1"
    if not cpu_skipped:
        ok &= ratio < 1.2
    rows.append(f"cpu G9/G5={ratio:.3f} (G9 {best['G9']:.2f} s, G5 {best['G5']:.2f} s)"
                + (" (CPU bound skipped on this runner)" if cpu_skipped else ""))
    return " ".join(rows), ok, "nonfinite 0; peak <= the device's designed gain + 0.1 dB (Amendment 10) and last-second RMS <= first-second RMS, synth/max self-oscillation within 0.5 dB (Amendment 11); CPU < 1.2x"


# ---------------------------------------------------------------- R2
R2_PARAMS = {"seq_play": 1, "seq_swing": 62, "seq_tempo": 120, "pad1_cutoff": 900, "pad3_pitch": -5,
             "pad7_pan": -0.6, "synth1_osc2_level": -12, "synth1_osc2_detune": 9, "synth1_cutoff": 1800,
             "synth2_osc1_wave": 1, "synth2_attack": 60, "synth3_resonance": 0.5, "master_volume": -3,
             "fx2_mix": 40}


def r2(ctx: Context):
    """G10 through engine A; A's state (parameters, active set, pad samples, patterns) into a fresh engine B;
    G10 again through B. B gets nothing from the scenario but the input and the MIDI."""
    audio, midi, n = _g10(48000)
    active = [d for d in ALL_DEVICES if d != "synth3"]
    extra = {"active": active, "params": {**ROUTED_KINDS, **R2_PARAMS}, "patterns": {"7": [100, 0] * 8, "2": [0, 90, 0, 0] * 4},
             "roundTripOutput": str(ctx.workdir / "R2.b.wav")}
    a, _ = ctx.render("R2", _engine_scenario(48000, n, midi, [512], extra), audio)
    from lib.wavio import read_wav
    b, _ = read_wav(ctx.workdir / "R2.b.wav")
    diff = float(np.max(np.abs(a.astype(np.float64) - b.astype(np.float64))))
    db = 20 * np.log10(diff) if diff > 0 else -np.inf
    return f"max_diff={diff:.3e} ({db:.1f} dBFS; A peak {float(np.max(np.abs(a))):.3f})", diff <= 1e-6, "<= -120 dBFS (1e-6)"


# ---------------------------------------------------------------- allocation row
def alloc_g10(ctx: Context):
    """Spec 6 over the whole engine: heap events inside process() while G10 renders with every device active."""
    audio, midi, n = _g10(48000)
    rows, ok = [], True
    for tag, blocks in (("512", [512]), ("primes", _random_primes())):
        _, rep = ctx.render(f"ALLOC_{tag}", _engine_scenario(48000, n, midi, blocks), audio)
        if rep.get("processAllocs") is None:
            raise Blocked("the allocation counter is not available in this build (macOS libmalloc only, not under ASan)")
        ok &= rep["processAllocs"] == 0 and rep["processFrees"] == 0
        rows.append(f"{tag}:allocs={rep['processAllocs']},frees={rep['processFrees']}")
    return " ".join(rows), ok, "0 allocations and 0 frees"


CROSS_MEASUREMENTS = {"X1": x1, "X2": x2, "X3": x3, "R2": r2, "ALLOC_G10": alloc_g10}
