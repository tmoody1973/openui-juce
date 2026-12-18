"""Measurement functions. Each takes a Context and returns (measured_text, passed, pass_mark_text).
Add a new measurement: write the function, add one entry to MEASUREMENTS."""
import json
import subprocess
from pathlib import Path

import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gen"))
import generators as gen  # noqa: E402  (reference signals: called, never hand-written)

from lib.wavio import read_wav, write_wav


class Blocked(Exception):
    """Raise from a measurement whose reference or input is not available yet."""


class Context:
    def __init__(self, render_exe, workdir):
        self.render_exe, self.workdir = render_exe, Path(workdir)

    def render(self, name, scenario, input_audio=None):
        """Runs dsp_render. Returns (output float32 array, report dict)."""
        w = self.workdir
        scenario = dict(scenario, output=str(w / f"{name}.out.wav"), report=str(w / f"{name}.report.json"))
        if input_audio is not None:
            write_wav(w / f"{name}.in.wav", input_audio, scenario["sampleRate"])
            scenario["input"] = str(w / f"{name}.in.wav")
        path = w / f"{name}.scenario.json"
        path.write_text(json.dumps(scenario))
        r = subprocess.run([self.render_exe, str(path)], capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f"dsp_render failed ({r.returncode}): {r.stderr.strip()}")
        out, _ = read_wav(scenario["output"])
        return out, json.loads(Path(scenario["report"]).read_text())


def run0(ctx):
    """Runner self-test: a 1 kHz sine through a passthrough, many block sizes, must be bit-identical."""
    sr, n = 48000, 48000
    sine = np.sin(2 * np.pi * 1000 * np.arange(n) / sr).astype(np.float32)
    audio = np.stack([sine, sine], axis=1)
    out, _ = ctx.render("RUN0", {"sampleRate": sr, "blockSizes": [1, 3, 7, 13, 37, 113, 257, 512],
                                 "lengthSamples": n, "device": "passthrough"}, audio)
    differing = int(np.count_nonzero(out.view(np.uint32) != audio.view(np.uint32))) if out.shape == audio.shape else -1
    return f"differing_samples={differing}", differing == 0, "differing_samples=0"


def run1(ctx):
    """Runner self-test: a scenario MIDI event omitting channel/velocity/on gets the defaults (1, 127, on)."""
    n = 8
    out, _ = ctx.render("RUN1", {"sampleRate": 48000, "blockSizes": [8], "lengthSamples": n, "device": "midiprobe",
                                 "midi": [{"sample": 0, "note": 36}]}, np.zeros((n, 2), np.float32))
    on, ch, vel = float(out[0, 0]), round(float(out[1, 0]) * 16), round(float(out[2, 0]) * 127)
    return f"on={on:g} channel={ch} velocity={vel}", (on, ch, vel) == (1.0, 1, 127), "on=1 channel=1 velocity=127"


def run_blocked(ctx):
    """Runner self-test: a blocked measurement exits 77 and never prints PASS."""
    raise Blocked("self-test")


def p10(ctx):
    """P10 lo-fi quantiser alone, G7 ramp: all multiples of 2^-11 exactly; none outside [-1, 2047/2048]."""
    ramp = gen.g7_ramp()
    out, _ = ctx.render("P10", {"sampleRate": 48000, "blockSizes": [512], "lengthSamples": len(ramp),
                                "device": "lofi_quantise"}, ramp)
    y = out[:, 0].astype(np.float64)
    scaled = y * 2048.0
    off_grid = int(np.count_nonzero(scaled != np.round(scaled)))
    outside = int(np.count_nonzero((y < -1.0) | (y > 2047.0 / 2048.0)))
    levels = len(np.unique(y))
    return (f"off_grid={off_grid} outside={outside} levels={levels}",
            off_grid == 0 and outside == 0 and levels == 4096,
            "off_grid=0 outside=0 (all 4096 levels reached)")


def p11(ctx):
    """P11 lo-fi rate alone, G7 ramp: each run of equal values is floor or ceil of fs/26040."""
    ramp, fs = gen.g7_ramp(), 48000
    out, _ = ctx.render("P11", {"sampleRate": fs, "blockSizes": [512], "lengthSamples": len(ramp),
                                "device": "lofi_rate"}, ramp)
    y = out[:, 0]
    edges = np.flatnonzero(np.diff(y) != 0)
    runs = np.diff(edges)  # the first and last runs are cut by the file boundaries
    lo, hi = int(np.floor(fs / 26040)), int(np.ceil(fs / 26040))
    bad = int(np.count_nonzero((runs < lo) | (runs > hi)))
    return f"runs={len(runs)} min={runs.min()} max={runs.max()} bad={bad}", bad == 0 and len(runs) > 1000, f"every run in [{lo}, {hi}]"


def p12(ctx):
    """P12 26 s limit: 25.9 s then 0.2 s with the limit on: the second is refused, 0.1 +- 0.05 s left."""
    rate = 8000  # length fixtures: they test durations, not signal processing
    for name, seconds in (("P12_a.wav", 25.9), ("P12_b.wav", 0.2)):
        write_wav(ctx.workdir / name, gen.sine(440, -6, seconds, rate), rate)
    _, report = ctx.render("P12", {"sampleRate": 48000, "blockSizes": [8], "lengthSamples": 8, "device": "passthrough",
                                   "cap": True, "samples": {"1": str(ctx.workdir / "P12_a.wav"),
                                                            "2": str(ctx.workdir / "P12_b.wav")}},
                           np.zeros((8, 2), np.float32))
    first, second = report["loads"]
    left = float(second["remainingSeconds"])
    ok = first["ok"] and not second["ok"] and second["reason"] == "over the 26 s limit" and abs(left - 0.1) <= 0.05
    return f"first_ok={first['ok']} second_ok={second['ok']} reason={second['reason']!r} left={left:.3f}", ok, "refused; 0.1 +- 0.05 s"


MEASUREMENTS = {"RUN0": run0, "RUN1": run1, "RUN_BLOCKED": run_blocked,
                "P10": p10, "P11": p11, "P12": p12}


from lib.pads_measure import PAD_MEASUREMENTS  # noqa: E402  (after Context and gen exist: pads_measure imports them)
MEASUREMENTS.update(PAD_MEASUREMENTS)

from lib.synth_measure import SYNTH_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(SYNTH_MEASUREMENTS)

from lib.fx_measure import FX_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(FX_MEASUREMENTS)

from lib.seq_measure import SEQ_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(SEQ_MEASUREMENTS)

from lib.master_measure import MASTER_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(MASTER_MEASUREMENTS)

from lib.analysis_measure import ANALYSIS_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(ANALYSIS_MEASUREMENTS)

from lib.loudness_measure import LOUDNESS_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(LOUDNESS_MEASUREMENTS)

from lib.cross_measure import CROSS_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(CROSS_MEASUREMENTS)

from lib.click_measure import CLICK_MEASUREMENTS  # noqa: E402
MEASUREMENTS.update(CLICK_MEASUREMENTS)
