"""Analysis measurements A1-A6 (docs/dsp-spec.md 3.6, 7.2). The tap runs alone on the input ("analysis" device);
the CLI reads its meters after every block, as the UI timer would, and writes them into the report.
Expected values come from the spec text and from Rec. ITU-R BS.1770-5, never from the C++ code.
Registered into MEASUREMENTS by measure.py."""
import math

import numpy as np

from lib.measure import Blocked, Context, gen
from lib.master_measure import SIX_RATES

# Rec. ITU-R BS.1770-5 (11/2023), Annex 1, Table 1 (p. 4) and Table 2 (p. 5): (b0, b1, b2), (1, a1, a2) at 48 kHz.
BS1770_STAGE1 = ((1.53512485958697, -2.69169618940638, 1.19839281085285), (1.0, -1.69065929318241, 0.73248077421585))
BS1770_STAGE2 = ((1.0, -2.0, 1.0), (1.0, -1.99004745483398, 0.99007225036621))

FFT_SIZE, BANDS, BAND_LO, BAND_HI = 2048, 64, 20.0, 20000.0  # spec 3.6 spectrum


def _stereo(x) -> np.ndarray:
    x = np.asarray(x, np.float32)
    return np.stack([x, x], axis=1)


def _analyse(ctx: Context, name: str, fs: int, x) -> dict:
    scenario = {"sampleRate": fs, "blockSizes": [512], "lengthSamples": len(x), "device": "analysis"}
    _, report = ctx.render(name, scenario, _stereo(x))
    return report["meters"]


def _per_rate(ctx, tag: str, key: str, make, want: float, tol: float):
    rows, worst = [], 0.0
    for fs in SIX_RATES:
        got = float(_analyse(ctx, f"{tag}_{fs}", fs, make(fs))[key])
        worst = max(worst, abs(got - want))
        rows.append(f"{fs / 1000:g}k={got:.4f}")
    return f"worst |err| {worst:.4f} dB [{' '.join(rows)}]", worst <= tol, f"{want:+.2f} +- {tol} dB"


def a1(ctx):
    """G2 997 Hz at -6 dBFS (peak), 2 s: $meter_peak_l."""
    return _per_rate(ctx, "A1", "meter_peak_l", lambda fs: gen.sine(997, -6, 2, fs), -6.00, 0.01)


def a2(ctx):
    """G2 997 Hz at 0 dBFS, 2 s: $meter_rms_l (300 ms rectangular window; a full-scale sine reads -3.01)."""
    return _per_rate(ctx, "A2", "meter_rms_l", lambda fs: gen.sine(997, 0, 2, fs), -3.01, 0.01)


def _biquad_h(b, a, f, fs):
    z = np.exp(-1j * 2 * np.pi * f / fs)
    return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)


def _table_db(f) -> np.ndarray:
    h = _biquad_h(*BS1770_STAGE1, f, 48000) * _biquad_h(*BS1770_STAGE2, f, 48000)
    return 20 * np.log10(np.abs(h))


def a3(ctx):
    """48 kHz: the derived (bilinear) K-weighting and the one the tap uses, each from its impulse response,
    against the BS.1770 table's magnitude, 20 Hz - 20 kHz."""
    fs, rows, worst = 48000, [], 0.0
    for kind in ("kweighting_derived", "kweighting"):
        scenario = {"sampleRate": fs, "blockSizes": [512], "lengthSamples": 2 * fs, "device": kind}
        y, _ = ctx.render(f"A3_{kind}", scenario, _stereo(gen.impulse(2, fs)))
        f = np.fft.rfftfreq(len(y), 1.0 / fs)
        sel = (f >= 20.0) & (f <= 20000.0)
        got = 20 * np.log10(np.abs(np.fft.rfft(y[:, 0].astype(np.float64)))[sel])
        err = float(np.max(np.abs(got - _table_db(f[sel]))))
        worst = max(worst, err)
        rows.append(f"{kind}={err:.6f}")
    return f"max |dB diff| {worst:.6f} [{' '.join(rows)}]", worst <= 0.01, "<= 0.01 dB, 20 Hz - 20 kHz"


def a4(ctx):
    raise Blocked("EBU Tech 3341 not supplied (design 8 item 1): the case list must be checked against the document")


def a5(ctx):
    raise Blocked("official EBU Tech 3341 WAV set not supplied by the owner")


def _band_of(f: float) -> int:
    """Spec 3.6: 64 log bands, 20 Hz - 20 kHz; band b covers [20 x 1000^(b/64), 20 x 1000^((b+1)/64))."""
    return int(math.floor(BANDS * math.log(f / BAND_LO) / math.log(BAND_HI / BAND_LO)))


def a6(ctx):
    """G2 at 0 dBFS on the bin centre nearest 1 kHz, 1 s: the level of the band holding that bin."""
    rows, worst = [], 0.0
    for fs in SIX_RATES:
        k = round(1000 * FFT_SIZE / fs)
        f = k * fs / FFT_SIZE
        got = float(_analyse(ctx, f"A6_{fs}", fs, gen.sine(f, 0, 1, fs))["spectrum"][_band_of(f)])
        worst = max(worst, abs(got))
        rows.append(f"{fs / 1000:g}k/{f:.2f}Hz={got:+.4f}")
    return f"worst |level| {worst:.4f} dB [{' '.join(rows)}]", worst <= 0.1, "0 +- 0.1 dB"


ANALYSIS_MEASUREMENTS = {"A1": a1, "A2": a2, "A3": a3, "A4": a4, "A5": a5, "A6": a6}
