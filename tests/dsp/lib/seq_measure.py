"""Sequencer measurements Q1-Q4 (docs/dsp-spec.md 3.4 and 7.2). Expected onsets come from the spec 3.4 swing
formula, written out here from the spec text (never from the C++ code). Measured onsets are found in the rendered
output of pad 1 playing the G7 click. Registered into MEASUREMENTS by measure.py."""
import math

import numpy as np

from lib.wavio import write_wav
from lib.measure import Context, gen

FS, BPM = 48000, 92.0
SWINGS = (50.0, 58.0, 66.67, 75.0)
Q2_SEED = 0x5EC0  # fixed seed for Q2's random block sizes (printed with the result)
REPEAT_1_16 = 4   # seq_repeat choice index: Off, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32


def spec_onset(k: int, swing_pct: float, fs: float = FS, bpm: float = BPM, start: int = 0) -> int:
    """Spec 3.4: T16 = fs x 60 / (BPM x 4); s = swing / 100; offset = (2s - 1) x T16 on even steps;
    onset(k, 1-based) = round((k - 1) x T16 + (k even ? offset : 0)) + start, halves rounding up."""
    t16 = fs * 60 / (bpm * 4)
    s = swing_pct / 100
    offset = (2 * s - 1) * t16
    return math.floor((k - 1) * t16 + (offset if k % 2 == 0 else 0) + 0.5) + start


def spec_onsets_before(n: int, swing_pct: float) -> list[int]:
    out, k = [], 1
    while (t := spec_onset(k, swing_pct)) < n:
        out.append(t)
        k += 1
    return out


def find_onsets(y: np.ndarray, gap: int = 1000) -> np.ndarray:
    """Indices where |y| first rises above 1% of the peak after at least `gap` quiet samples."""
    above = np.flatnonzero(np.abs(y) > 0.01 * float(np.max(np.abs(y))))
    if len(above) == 0:
        return above
    keep = np.concatenate(([True], np.diff(above) > gap))
    return above[keep]


def _render(ctx: Context, name: str, n: int, params: dict, blocks=(512,), host=None, midi=(),
            pattern: bool = True, output_from: int = 0, max_block: int = 0) -> np.ndarray:
    click = ctx.workdir / "Q_click.wav"
    write_wav(click, np.asarray(gen.g7_click(), np.float32), FS)
    scenario = {"sampleRate": FS, "blockSizes": list(blocks), "lengthSamples": n, "device": "pads",
                "params": params, "samples": {"1": str(click)}, "outputFrom": output_from, "maxBlock": max_block,
                "midi": [{"sample": int(s), "note": 36, "velocity": 127, "on": on} for s, on in midi]}
    if pattern:
        scenario["patterns"] = {"1": [127] * 16}
    if host is not None:
        scenario["hostClock"] = host
    out, _ = ctx.render(name, scenario)
    return out[:, 0].astype(np.float64)


def _compare(got, want, tol: int):
    """(ok, text): same count and every onset within tol samples; text shows the first and last pair."""
    got = [int(x) for x in got]
    if len(got) != len(want):
        return False, f"count {len(got)} want {len(want)}"
    err = max((abs(g - w) for g, w in zip(got, want)), default=0)

    def pairs(idx) -> str:   # measured/expected
        return " ".join(f"{got[i]}/{want[i]}" for i in idx)

    first, last = pairs(range(min(2, len(got)))), pairs(range(max(0, len(got) - 2), len(got)))
    return err <= tol, f"n={len(got)} max_err={err} first[{first}] last[{last}]"


def q1(ctx):
    rows, ok = [], True
    n = int(32 * FS * 60 / (BPM * 4))   # two bars of 16ths
    for sw in SWINGS:
        y = _render(ctx, f"Q1_{sw:g}", n, {"seq_play": 1, "seq_tempo": BPM, "seq_swing": sw})
        good, text = _compare(find_onsets(y), spec_onsets_before(n, sw), 0)
        ok &= good
        rows.append(f"{sw:g}%: {text}")
    return " | ".join(rows), ok, "onsets = spec 3.4 formula, exact (0 samples)"


def boundary_blocks(onsets: list[int], n: int) -> list[int]:
    """Block sizes whose boundaries land on each expected onset, one sample before it, or one after, in turn."""
    cuts = sorted({t + (0, -1, 1)[i % 3] for i, t in enumerate(onsets) if t > 1} | {n})
    return [b - a for a, b in zip([0] + cuts[:-1], cuts)]


def q2(ctx):
    rng = np.random.default_rng(Q2_SEED)
    random_blocks = rng.integers(1, 2049, size=4096).tolist()
    rows, ok = [f"seed=0x{Q2_SEED:X} blocks=1..2048"], True
    n = int(32 * FS * 60 / (BPM * 4))
    for sw in SWINGS:
        want = spec_onsets_before(n, sw)
        # Case A: random block sizes. Case B: boundaries on, 1 before and 1 after each onset; prepared for 512, so
        # every block (about one 16th long) is larger than prepare's size and is split into chunks.
        for case, blocks, max_block in (("rand", random_blocks, 0), ("edge", boundary_blocks(want, n), 512)):
            # seq_tempo 120 and seq_play off: the host's playhead alone drives the sequencer
            y = _render(ctx, f"Q2_{case}_{sw:g}", n, {"seq_play": 0, "seq_tempo": 120, "seq_swing": sw},
                        blocks=blocks, host={"bpm": BPM, "ppqStart": 0.0, "playing": True}, max_block=max_block)
            good, text = _compare(find_onsets(y), want, 1)
            ok &= good
            rows.append(f"{case} {sw:g}%: {text}" + (f" blocks={len(blocks)} max={max(blocks)}" if case == "edge" else ""))
    return " | ".join(rows), ok, "onsets = formula from the host's ppq +- 1 sample"


def q3(ctx):
    """Q1 for 10 minutes, at each of Q1's four swings."""
    n, rows, ok = 10 * 60 * FS, [], True
    for sw in SWINGS:
        want = spec_onsets_before(n, sw)[-16:]
        start = want[0] - 3000   # quiet: the previous onset is at least 0.5 T16 (3913 samples) earlier
        y = _render(ctx, f"Q3_{sw:g}", n, {"seq_play": 1, "seq_tempo": BPM, "seq_swing": sw}, output_from=start)
        good, text = _compare(find_onsets(y) + start, want, 0)
        ok &= good
        rows.append(f"{sw:g}%: {text}")
    return "10 min, last 16 onsets: " + " | ".join(rows), ok, "last 16 onsets = formula, exact"


def q4(ctx):
    sw, press = 58.0, 10000
    release = press + 2 * FS
    n = release + 20000
    want = [press] + [t for t in spec_onsets_before(release, sw) if t > press]
    y = _render(ctx, "Q4", n, {"seq_play": 0, "seq_tempo": BPM, "seq_swing": sw, "seq_repeat": REPEAT_1_16},
                midi=((press, True), (release, False)), pattern=False)
    good, text = _compare(find_onsets(y), want, 0)
    return f"press {press}, release {release}: {text}", good, "first at the press; the rest on swung 1/16 lines, exact"


SEQ_MEASUREMENTS = {"Q1": q1, "Q2": q2, "Q3": q3, "Q4": q4}
