"""Pad measurements P1-P9 and P13 (docs/dsp-spec.md 7.2). Reference signals come from gen/generators.py.
Gains are ratios between renders (or against the sample's own, known load gain), so the -6 dBFS load
normalisation (spec decision 4) cancels. Registered into MEASUREMENTS by measure.py."""
import math

import numpy as np

from lib.wavio import write_wav
from lib.measure import Context, gen

RATES = (44100, 48000, 96000, 192000)
NORM = 10 ** (-6 / 20)          # load normalisation: peak -> -6 dBFS (spec decision 4)
CENTRE = math.sqrt(0.5)         # constant-power pan at centre


def _pad_render(ctx: Context, name, fs, audio, file_rate, seconds, params=None, hits=((0, 36, 127),), swaps=None, blocks=(512,)):
    """Loads `audio` (mono float array) as pad 1, hits per `hits` (sample, note, velocity), returns (left, right)."""
    path = ctx.workdir / f"{name}.sample.wav"
    write_wav(path, np.asarray(audio, np.float32), file_rate)
    scenario = {"sampleRate": fs, "blockSizes": list(blocks), "lengthSamples": int(seconds * fs), "device": "pads",
                "params": params or {}, "samples": {"1": str(path)},
                "midi": [{"sample": int(s), "note": n, "velocity": v} for s, n, v in hits]}
    if swaps:
        scenario["swaps"] = [{"sample": int(s), "pad": 1, "path": str(p)} for s, p in swaps]
    out, _ = ctx.render(name, scenario)
    return out[:, 0].astype(np.float64), out[:, 1].astype(np.float64)


def _mean_level(y, fs, a, b):
    return float(np.mean(y[int(a * fs):int(b * fs)]))


def _db(x):
    return 20 * math.log10(x)


def _crossing_frequency(y, fs, a, b):
    """Mean frequency over [a, b] s from linearly interpolated rising zero crossings."""
    seg = y[int(a * fs):int(b * fs)]
    seg = seg - np.mean(seg)
    idx = np.flatnonzero((seg[:-1] < 0) & (seg[1:] >= 0))
    t = idx + (-seg[idx]) / (seg[idx + 1] - seg[idx])
    return (len(t) - 1) * fs / (t[-1] - t[0])


def _fit(seg, fs, f0):
    """Least-squares DC + sine at the frequency (golden section around f0) minimising the residual.
    Returns (frequency, amplitude, dc, residual_rms)."""
    t = np.arange(len(seg)) / fs

    def solve(f):
        m = np.stack([np.sin(2 * np.pi * f * t), np.cos(2 * np.pi * f * t), np.ones_like(t)], axis=1)
        c, *_ = np.linalg.lstsq(m, seg, rcond=None)
        return float(np.sqrt(np.mean((seg - m @ c) ** 2))), c

    lo, hi = f0 * (1 - 3e-4), f0 * (1 + 3e-4)
    phi = (math.sqrt(5) - 1) / 2
    for _ in range(40):
        a, b = hi - phi * (hi - lo), lo + phi * (hi - lo)
        if solve(a)[0] < solve(b)[0]:
            hi = b
        else:
            lo = a
    f = (lo + hi) / 2
    rms, c = solve(f)
    return f, float(math.hypot(c[0], c[1])), float(c[2]), rms


def p1(ctx):
    audio = gen.sine(1000, -6, 5, 48000)
    worst, rows = 0.0, []
    for fs in RATES:
        for st in (0, 12, -12, 7):
            y, _ = _pad_render(ctx, f"P1_{fs}_{st}", fs, audio, 48000, 2.6, {"pad1_pitch": st})
            f = _crossing_frequency(y, fs, 0.2, 2.2)
            cents = 1200 * math.log2(f / (1000 * 2 ** (st / 12)))
            worst = max(worst, abs(cents))
            rows.append(f"{fs // 1000 if fs % 1000 == 0 else fs / 1000:g}k/{st:+d}st={cents:+.4f}c")
    return "max_err=%.4f cent [%s]" % (worst, " ".join(rows)), worst <= 0.1, "1000 x 2^(st/12) +- 0.1 cent"


def p2(ctx):
    audio = gen.sine(1000, -6, 5, 44100)
    worst, rows = 0.0, []
    for fs in RATES:
        y, _ = _pad_render(ctx, f"P2_{fs}", fs, audio, 44100, 2.6)
        cents = 1200 * math.log2(_crossing_frequency(y, fs, 0.2, 2.2) / 1000)
        worst = max(worst, abs(cents))
        rows.append(f"{fs}={cents:+.4f}c")
    return "max_err=%.4f cent [%s]" % (worst, " ".join(rows)), worst <= 0.1, "1000 Hz +- 0.1 cent"


def p3(ctx):
    audio = gen.sine(1000, -6, 5, 48000)
    worst, rows = -999.0, []
    for fs in RATES:
        y, _ = _pad_render(ctx, f"P3_{fs}", fs, audio, 48000, 2.6, {"pad1_pitch": 7})
        seg = y[int(0.2 * fs):int(1.8 * fs)]
        f, amp, _, rms = _fit(seg, fs, 1000 * 2 ** (7 / 12))
        thdn = _db(rms / (amp / math.sqrt(2)))
        worst = max(worst, thdn)
        rows.append(f"{fs}={thdn:.1f}dB")
    return "worst=%.1f dB [%s]" % (worst, " ".join(rows)), worst <= -60.0, "THD+N <= -60 dB"


def p4(ctx):
    ramp = gen.g7_ramp()
    gain = NORM / float(np.max(np.abs(ramp.astype(np.float32)))) * CENTRE
    worst, rows = 0.0, []
    for fs in RATES:
        y, _ = _pad_render(ctx, f"P4_{fs}", fs, ramp, 48000, 0.2, {"pad1_start": 50})
        n = np.arange(200, 2000)
        frame = (y[200:2000] / gain + 1.0) * (len(ramp) - 1) / 2.0 - n * (48000 / fs)
        err = float(np.mean(frame)) - 24000.0
        worst = max(worst, abs(err))
        rows.append(f"{fs}={err:+.3f}")
    return "max_err=%.3f frames [%s]" % (worst, " ".join(rows)), worst <= 1.0, "start at frame 24,000 +- 1 frame"


def _crossing(y, level, rising, start=0):
    """Fractional index of the first crossing of `level` at or after `start`."""
    above = y >= level
    idx = np.flatnonzero((~above[start:-1] & above[start + 1:]) if rising else (above[start:-1] & ~above[start + 1:])) + start
    i = idx[0]
    return i + (level - y[i]) / (y[i + 1] - y[i])


def p5(ctx):
    """Direct count: the envelope multiplies after the filter (spec 3.1 order), so the output holds the
    envelope exactly. Samples to reach full level = index of the first sample within a quarter ramp step
    of the steady level, plus one."""
    dc, worst, rows = gen.g7_dc(), 0.0, []
    for fs in RATES:
        want = round(0.1 * fs)
        y, _ = _pad_render(ctx, f"P5_{fs}", fs, dc, 48000, 1.0, {"pad1_attack": 100})
        full = _mean_level(y, fs, 0.5, 0.9)
        n = int(np.flatnonzero(y >= full * (1.0 - 0.25 / want))[0]) + 1
        worst = max(worst, abs(n - want))
        rows.append(f"{fs}={n}(want {want})")
    return "max_err=%d samples [%s]" % (worst, " ".join(rows)), worst <= 1, "round(0.1 fs) +- 1"


def p6(ctx):
    """Direct count: samples from the peak (the first sample) to the first exact 0."""
    dc, worst, rows = gen.g7_dc(), 0.0, []
    for fs in RATES:
        want = round(0.5 * fs)
        y, _ = _pad_render(ctx, f"P6_{fs}", fs, dc, 48000, 1.0, {"pad1_decay": 500})
        n = int(np.flatnonzero(y == 0.0)[0]) + 1
        worst = max(worst, abs(n - want))
        rows.append(f"{fs}={n}(want {want})")
    return "max_err=%d samples [%s]" % (worst, " ".join(rows)), worst <= 1, "round(0.5 fs) +- 1"


def p7(ctx):
    dc, rows, ok = gen.g7_dc(), [], True
    for fs in RATES:
        def render(tag, params, vel=127):
            return _pad_render(ctx, f"P7_{fs}_{tag}", fs, dc, 48000, 1.0, params, hits=((0, 36, vel),))

        def level(tag, params, vel=127, ch=0):
            return _mean_level(render(tag, params, vel)[ch], fs, 0.4, 0.9)

        base = level("base", {})
        g_level = _db(level("lvl", {"pad1_level": -6}) / base)
        g_vel = _db(level("vel", {}, 64) / base)
        left_hard = level("hardL", {"pad1_pan": -1})
        g_pan = _db(base / left_hard)
        far = abs(level("hardL", {"pad1_pan": -1}, ch=1)) / left_hard
        far2 = abs(level("hardR", {"pad1_pan": 1}, ch=0)) / level("hardR", {"pad1_pan": 1}, ch=1)
        far_db = _db(max(far, far2, 1e-30))
        ok &= (abs(g_level + 6.0) <= 0.01 and abs(g_vel + 17.86) <= 0.01 and abs(g_pan + 3.01) <= 0.01 and far_db <= -120.0)
        rows.append(f"{fs}: level={g_level:+.4f} vel={g_vel:+.4f} pan={g_pan:+.4f} far={far_db:.1f}dB")
    return " | ".join(rows), ok, "-6.00, -17.86, -3.01 dB +- 0.01; far side <= -120 dB"


def _band_gain_db(out, ref, fs, fc, half_oct, seconds=10.0, f0=20.0, f1=20000.0):
    """Gain of out over ref in a Hann-weighted window half_oct either side of fc on the log sweep."""
    k = math.log(f1 / f0)
    a = int(seconds * math.log(fc * 2 ** -half_oct / f0) / k * fs)
    b = int(seconds * math.log(fc * 2 ** half_oct / f0) / k * fs)
    w = np.hanning(b - a)
    return 10 * math.log10(float(np.sum(w * out[a:b] ** 2) / np.sum(w * ref[a:b] ** 2)))


def _sweep_reference(fs):
    sweep = gen.log_sweep(10, fs)
    peak = float(np.max(np.abs(sweep.astype(np.float32))))
    return sweep, sweep.astype(np.float32).astype(np.float64) * NORM / peak * CENTRE


def _tpt_gain_db(f, fc, fs, q=0.7071):
    """Exact magnitude of the digital TPT (bilinear) 2nd-order low-pass at f: the analog prototype in the warped
    frequency tan(pi f / fs) / tan(pi fc / fs)."""
    w = math.tan(math.pi * f / fs) / math.tan(math.pi * fc / fs)
    return -10 * math.log10((1 - w * w) ** 2 + (w / q) ** 2)


def p8(ctx):
    """Gain at fc -3.01 +- 0.1 dB; slope 4fc -> 8fc against the exact digital response +- 0.5 dB (design 6.11)."""
    rows, ok = [], True
    for fs in RATES:
        sweep, ref = _sweep_reference(fs)
        for fc in (100, 200, 500, 1000, 2000, 5000, 10000, 0.25 * fs):
            if fc * 2 ** 0.05 > 20000:
                rows.append(f"{fs}/{fc:g}Hz n/m(>20kHz)")
                continue
            y, _ = _pad_render(ctx, f"P8_{fs}_{int(fc)}", fs, sweep, fs, 10.3, {"pad1_cutoff": fc})
            gain = _band_gain_db(y, ref, fs, fc, 0.05)
            ok &= abs(gain + 3.01) <= 0.1
            text = f"{fs}/{fc:g}Hz g={gain:+.3f}"
            if 8 * fc < fs / 2 and 8 * fc * 2 ** 0.05 <= 20000:
                slope = _band_gain_db(y, ref, fs, 8 * fc, 0.05) - _band_gain_db(y, ref, fs, 4 * fc, 0.05)
                exact = _tpt_gain_db(8 * fc, fc, fs) - _tpt_gain_db(4 * fc, fc, fs)
                ok &= abs(slope - exact) <= 0.5
                text += f" s={slope:+.2f}(exact {exact:+.2f})"
            else:
                text += " s=n/m(8fc beyond Nyquist or 20kHz)"
            rows.append(text)
    return " ".join(rows), ok, "gain at fc -3.01 +- 0.1 dB; slope 4fc->8fc = exact TPT response +- 0.5 dB; n/m = not measurable"


def p9(ctx):
    rows, ok = [], True
    for fs in RATES:
        sweep, ref = _sweep_reference(fs)
        for fc in [f for f in (2000, 5000, 10000, 0.25 * fs) if f * 2 ** 0.01 <= 20000 and f <= 0.25 * fs]:
            y, _ = _pad_render(ctx, f"P9_{fs}_{int(fc)}", fs, sweep, fs, 10.3, {"pad1_cutoff": fc, "pad1_resonance": 1.0})
            gain = _band_gain_db(y, ref, fs, fc, 0.01)
            ok &= abs(gain - 20.0) <= 0.1
            rows.append(f"{fs}/{fc:g}Hz={gain:+.3f}")
    return " ".join(rows), ok, "gain at fc +20.0 +- 0.1 dB (Q = 10)"


def p13(ctx):
    """G7 DC 0.5 sounding; swap the pad to G7 440 Hz; hit again (spec 7.2 P13, amendment 2)."""
    dc, tone = gen.g7_dc(), gen.sine(440, -6, 10, 48000)
    ok, rows = True, []
    for fs in RATES:
        tone_path = ctx.workdir / f"P13_{fs}.tone.wav"
        write_wav(tone_path, np.asarray(tone, np.float32), 48000)
        swap, hit2 = int(0.5 * fs), int(0.6 * fs)
        y, _ = _pad_render(ctx, f"P13_{fs}", fs, dc, 48000, 1.9, hits=((0, 36, 127), (hit2, 36, 127)),
                           swaps=[(swap, tone_path)], blocks=(64,))
        level = _mean_level(y, fs, 0.3, 0.49)
        held = _mean_level(y, fs, 0.51, 0.59)                  # after the swap, before the second hit
        step_before = float(np.max(np.abs(np.diff(y[swap - 2000:swap - 1800]))))
        step_swap = float(np.max(np.abs(np.diff(y[swap - 200:swap + 400]))))
        f, amp, dc_fit, _ = _fit(y[int(0.7 * fs):int(1.8 * fs)], fs, 440.0)
        cents = 1200 * math.log2(f / 440.0)
        ok &= (abs(held - level) <= 1e-5 * level and step_swap <= 1e-6 and abs(cents) <= 0.1
               and abs(dc_fit - level) <= 1e-4 * level and abs(amp / level - 1.0) <= 0.01)
        rows.append(f"{fs}: old_level={level:.5f} held_after_swap={held:.5f} max_step(swap)={step_swap:.2e} "
                    f"(before {step_before:.2e}) new_tone={f:.4f}Hz({cents:+.4f}c) dc_left={dc_fit:.5f} amp/level={amp / level:.4f}")
    return " | ".join(rows), ok, "old voice constant, no step; new voice 440 Hz +- 0.1 cent"


PAD_MEASUREMENTS = {"P1": p1, "P2": p2, "P3": p3, "P4": p4, "P5": p5, "P6": p6, "P7": p7, "P8": p8, "P9": p9, "P13": p13}
