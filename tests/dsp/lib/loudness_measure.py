"""A4 and A5 (spec 7.2, amendment 9): EBU Tech 3341 (V4, November 2023) Table 1 through the analysis tap.

A4 builds cases 1-5 from the document's definitions out of G2 (gen.sine) segments: 1 kHz at 48 kHz is 48 samples
a period and every duration is a whole number of periods, so the joins are phase-continuous. G8 (the EBU sine
cases as their own generator) is not built; see tests/dsp/gen/REVIEW.md.

A5 reads the owner's EBU loudness test set v05 from the folder in SIXTEEN_EBU_DIR (read only: dsp_render reads each
file in place and writes no audio). Each case is a fresh dsp_render process, so the meter starts reset."""
import json
import os
import subprocess
from pathlib import Path

import numpy as np

from lib.measure import Blocked, Context, gen

FS, BLOCK = 48000, 512
TOL_LU = 0.1
TP_HIGH, TP_LOW = 0.2, 0.4   # true peak: +0.2 / -0.4 dB


def _stereo(x):
    x = np.asarray(x, dtype=np.float32)
    return np.stack([x, x], axis=1)


def _tones(parts):
    """parts: [(dBFS peak per channel, seconds)], 1 kHz, joined in phase."""
    return _stereo(np.concatenate([gen.sine(1000, db, s, FS) for db, s in parts]))


def _meters(report):
    m = report["meters"]
    return m, m["capture"]


def _analyse_audio(ctx: Context, name, audio):
    scenario = {"sampleRate": FS, "blockSizes": [BLOCK], "lengthSamples": len(audio), "device": "analysis"}
    _, report = ctx.render(name, scenario, audio)
    return _meters(report)


def _analyse_file(ctx: Context, name, path: Path):
    """The file read in place by dsp_render; report only, no audio written."""
    w = ctx.workdir
    scenario = {"sampleRate": FS, "blockSizes": [BLOCK], "lengthSamples": 0, "device": "analysis",
                "input": str(path), "writeOutput": False,
                "output": str(w / f"{name}.unused.wav"), "report": str(w / f"{name}.report.json")}
    spath = w / f"{name}.scenario.json"
    spath.write_text(json.dumps(scenario))
    r = subprocess.run([ctx.render_exe, str(spath)], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"dsp_render failed on {path.name} ({r.returncode}): {r.stderr.strip()}")
    report = json.loads(Path(scenario["report"]).read_text())
    return _meters(report)


def _ok(got, want):
    return got is not None and np.isfinite(got) and abs(got - want) <= TOL_LU + 1e-9


def _fmt(x):
    return "none" if x is None else f"{x:.2f}"


# ---------------------------------------------------------------- A4
A4_CASES = {
    1: ([(-23, 20)], -23.0, True),
    2: ([(-33, 20)], -33.0, True),
    3: ([(-36, 10), (-23, 60), (-36, 10)], -23.0, False),
    4: ([(-72, 10), (-36, 10), (-23, 60), (-36, 10), (-72, 10)], -23.0, False),
    5: ([(-26, 20), (-20, 20.1), (-26, 20)], -23.0, False),
}


def a4(ctx):
    rows, passed = [], True
    for case, (parts, want, mse) in A4_CASES.items():
        m, c = _analyse_audio(ctx, f"A4_{case}", _tones(parts))
        got = {"I": m["loudness_integrated"]}
        if mse:
            got.update(M=m["loudness_momentary"], S=m["loudness_shortterm"])
        ok = all(_ok(v, want) for v in got.values())
        passed &= ok
        rows.append(f"case{case}:" + ",".join(f"{k}={_fmt(v)}" for k, v in got.items()) + ("" if ok else "!"))
    return " ".join(rows), passed, "I (and M, S for 1-2) = -23.0 (case 2: -33.0) +- 0.1 LU"


# ---------------------------------------------------------------- A5
def _ebu_dir():
    d = os.environ.get("SIXTEEN_EBU_DIR", "")
    if not d:
        raise Blocked("SIXTEEN_EBU_DIR is not set (the folder holding the EBU loudness test set v05)")
    return Path(d).expanduser()


def _file(folder: Path, name: str) -> Path:
    p = folder / name
    if not p.is_file():
        raise Blocked(f"EBU file missing: {name} (SIXTEEN_EBU_DIR={folder})")
    return p


# File names exactly as in v05 (several end in ".wav.wav").
def _case10_name(i): return f"seq-3341-10-{i}-24bit.wav"
def _case13_name(i): return f"seq-3341-13-{i}-24bit.wav" + ("" if i <= 2 else ".wav")


A5_PROGRAMME = {   # case: (file, expected, which values)
    1: ("seq-3341-1-16bit.wav", -23.0, "MSI"),
    2: ("seq-3341-2-16bit.wav", -33.0, "MSI"),
    3: ("seq-3341-3-16bit-v02.wav", -23.0, "I"),
    4: ("seq-3341-4-16bit-v02.wav", -23.0, "I"),
    5: ("seq-3341-5-16bit-v02.wav", -23.0, "I"),
    7: ("seq-3341-7_seq-3342-5-24bit.wav", -23.0, "I"),
    8: ("seq-3341-2011-8_seq-3342-6-24bit-v02.wav", -23.0, "I"),
}
A5_TRUE_PEAK = {
    15: ("seq-3341-15-24bit.wav.wav", -6.0), 16: ("seq-3341-16-24bit.wav.wav", -6.0),
    17: ("seq-3341-17-24bit.wav.wav", -6.0), 18: ("seq-3341-18-24bit.wav.wav", -6.0),
    19: ("seq-3341-19-24bit.wav.wav", 3.0), 20: ("seq-3341-20-24bit.wav.wav", 0.0),
    21: ("seq-3341-21-24bit.wav.wav", 0.0), 22: ("seq-3341-22-24bit.wav.wav", 0.0),
    23: ("seq-3341-23-24bit.wav.wav", 0.0),
}


def _read_times(n):
    """Time (s) of each meter read: after every 512-sample block."""
    return (np.arange(1, n + 1) * BLOCK) / FS


def _constant_after(series, after_s, want):
    s = np.asarray([np.nan if v is None else v for v in series], dtype=float)
    sel = s[_read_times(len(s)) > after_s]
    worst = float(np.nanmax(np.abs(sel - want))) if sel.size else float("inf")
    return worst, sel.size > 0 and not np.isnan(sel).any() and worst <= TOL_LU + 1e-9


def _successive_max(series, segment_s, count):
    s = np.asarray([-np.inf if v is None else v for v in series], dtype=float)
    t = _read_times(len(s))
    return [float(np.max(s[(t > i * segment_s) & (t <= (i + 1) * segment_s)])) for i in range(count)]


def _a5_programme(ctx, folder):
    rows, ok = [], True
    for case, (name, want, which) in A5_PROGRAMME.items():
        m, _ = _analyse_file(ctx, f"A5_{case}", _file(folder, name))
        got = {"I": m["loudness_integrated"]}
        if "M" in which:
            got.update(M=m["loudness_momentary"], S=m["loudness_shortterm"])
        good = all(_ok(v, want) for v in got.values())
        ok &= good
        rows.append(f"case{case}:" + ",".join(f"{k}={_fmt(v)}" for k, v in got.items()) + ("" if good else "!"))
    return rows, ok


def _a5_constant(ctx, folder):
    rows, ok = [], True
    for case, name, key, after in ((9, "seq-3341-9-24bit.wav", "shortterm_series", 3.0),
                                   (12, "seq-3341-12-24bit.wav", "momentary_series", 1.0)):
        m, _ = _analyse_file(ctx, f"A5_{case}", _file(folder, name))
        worst, good = _constant_after(m[key], after, -23.0)
        ok &= good
        rows.append(f"case{case}:max|{key[0].upper()}+23|after{after:g}s={worst:.3f}" + ("" if good else "!"))
    return rows, ok


def _a5_per_file(ctx, folder):
    rows, ok = [], True
    for case, name_of, key in ((10, _case10_name, "max_shortterm"), (13, _case13_name, "max_momentary")):
        got = []
        for i in range(1, 21):
            _, c = _analyse_file(ctx, f"A5_{case}_{i}", _file(folder, name_of(i)))
            got.append(c[key])
        bad = [i + 1 for i, v in enumerate(got) if not _ok(v, -23.0)]
        ok &= not bad
        rows.append(f"case{case}:[{' '.join(_fmt(v) for v in got)}]" + (f"!files{bad}" if bad else ""))
    return rows, ok


def _a5_live(ctx, folder):
    rows, ok = [], True
    want = [-38.0 + i for i in range(20)]
    for case, name, key, segment in ((11, "seq-3341-11-24bit.wav", "shortterm_series", 6.0),
                                     (14, "seq-3341-14-24bit.wav.wav", "momentary_series", 0.8)):
        m, _ = _analyse_file(ctx, f"A5_{case}", _file(folder, name))
        got = _successive_max(m[key], segment, 20)
        bad = [i for i, (g, w) in enumerate(zip(got, want)) if not _ok(g, w)]
        ok &= not bad
        rows.append(f"case{case}:[{' '.join(_fmt(v) for v in got)}]" + (f"!tones{bad}" if bad else ""))
    return rows, ok


def _a5_true_peak(ctx, folder):
    rows, ok = [], True
    for case, (name, want) in A5_TRUE_PEAK.items():
        _, c = _analyse_file(ctx, f"A5_{case}", _file(folder, name))
        got = c["max_true_peak"]
        good = got is not None and want - TP_LOW - 1e-9 <= got <= want + TP_HIGH + 1e-9
        ok &= good
        rows.append(f"case{case}:TP={_fmt(got)}" + ("" if good else "!"))
    return rows, ok


def a5(ctx):
    folder = _ebu_dir()
    if not folder.is_dir():
        raise Blocked(f"SIXTEEN_EBU_DIR={folder} is not a folder")
    rows, ok = [], True
    for part in (_a5_programme, _a5_constant, _a5_per_file, _a5_live, _a5_true_peak):
        r, good = part(ctx, folder)
        rows += r
        ok &= good
    return " ".join(rows), ok, "Tech 3341 Table 1 cases 1-5, 7-23: +- 0.1 LU; true peak +0.2/-0.4 dB"


LOUDNESS_MEASUREMENTS = {"A4": a4, "A5": a5}
