"""Master measurements M1-M4 (docs/dsp-spec.md 1, 3.5, 7.2). Expected values come from the spec text: the
ceiling -1.0 dBFS, L_lim = round(0.0015 x fs), volume in dB. The master device runs alone (design 6.10 item 2).
Registered into MEASUREMENTS by measure.py."""
import functools
import math

import numpy as np

from lib.measure import Context, gen

SIX_RATES = (44100, 48000, 88200, 96000, 176400, 192000)  # spec 1
CEILING_DB = -1.0


def l_lim(fs: int) -> int:
    """Spec 1: L_lim = round(0.0015 x fs), halves up (66, 72, 132, 144, 265, 288)."""
    return math.floor(0.0015 * fs + 0.5)


def _stereo(x) -> np.ndarray:
    x = np.asarray(x, np.float32)
    return np.stack([x, x], axis=1)


@functools.lru_cache(maxsize=None)
def _pink(seconds: float, fs: int) -> np.ndarray:
    return gen.pink_noise(seconds, fs)


def _master(ctx: Context, name: str, fs: int, audio, params=None):
    scenario = {"sampleRate": fs, "blockSizes": [512], "lengthSamples": len(audio), "device": "master",
                "params": params or {}}
    out, report = ctx.render(name, scenario, _stereo(audio))
    return out.astype(np.float64), report


def _db(x: float) -> float:
    return 20 * math.log10(x) if x > 0 else -math.inf


def _rms(x) -> float:
    return math.sqrt(float(np.mean(np.square(x, dtype=np.float64))))


def m1(ctx):
    """G5 + 12 dB (5 s) and G6 up to +24 (amendment 7): output sample peak <= -1.0 dBFS + 0.01 dB."""
    rows, worst = [], -math.inf
    for fs in SIX_RATES:
        for tag, x in (("G5+12", _pink(5, fs) * 10 ** (12 / 20)), ("G6", gen.bursts(fs, 24))):
            y, _ = _master(ctx, f"M1_{tag}_{fs}", fs, x)
            peak = _db(float(np.max(np.abs(y))))
            worst = max(worst, peak)
            rows.append(f"{fs / 1000:g}k/{tag}={peak:.4f}")
    mark = CEILING_DB + 0.01
    return f"worst peak {worst:.4f} dBFS [{' '.join(rows)}]", worst <= mark, f"<= {mark:.2f} dBFS"


def m2(ctx):
    """G2 1 kHz at -12 dBFS, limiter on: gain after 1 s (output RMS over [1 s, 2 s) vs the input delayed L_lim)."""
    rows, worst = [], 0.0
    for fs in SIX_RATES:
        x = gen.sine(1000, -12, 2, fs).astype(np.float32).astype(np.float64)
        y, _ = _master(ctx, f"M2_{fs}", fs, x)
        lag = l_lim(fs)
        g = _db(_rms(y[fs:, 0]) / _rms(x[fs - lag:len(x) - lag]))
        worst = max(worst, abs(g))
        rows.append(f"{fs / 1000:g}k={g:+.5f}")
    return f"worst |gain| {worst:.5f} dB [{' '.join(rows)}]", worst <= 0.01, "0 +- 0.01 dB"


def m3(ctx):
    """G3 through the master, limiter on and off: the impulse is at L_lim exactly; the report says the same."""
    rows, ok = [], True
    for fs in SIX_RATES:
        want = l_lim(fs)
        for on in (1, 0):
            y, report = _master(ctx, f"M3_{fs}_{on}", fs, gen.impulse(0.1, fs), {"master_limiter": on})
            at = int(np.argmax(np.abs(y[:, 0])))
            good = at == want and report["latencySamples"] == want
            ok &= good
            rows.append(f"{fs / 1000:g}k/{'on' if on else 'off'}={at}(rep {report['latencySamples']})")
    return " ".join(rows), ok, "L_lim exactly (66, 72, 132, 144, 265, 288), both states"


def m4(ctx):
    """G2 1 kHz at -20 dBFS, volume -6: gain over the second half (past the 20 ms smoothing)."""
    rows, worst = [], 0.0
    for fs in SIX_RATES:
        x = gen.sine(1000, -20, 2, fs).astype(np.float32).astype(np.float64)
        y, _ = _master(ctx, f"M4_{fs}", fs, x, {"master_volume": -6.0})
        lag = l_lim(fs)
        g = _db(_rms(y[fs:, 0]) / _rms(x[fs - lag:len(x) - lag]))
        worst = max(worst, abs(g + 6.0))
        rows.append(f"{fs / 1000:g}k={g:+.5f}")
    return f"worst |gain + 6| {worst:.5f} dB [{' '.join(rows)}]", worst <= 0.01, "-6.00 +- 0.01 dB"


MASTER_MEASUREMENTS = {"M1": m1, "M2": m2, "M3": m3, "M4": m4}
