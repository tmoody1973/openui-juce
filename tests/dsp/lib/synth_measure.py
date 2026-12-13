"""Synth measurements S1-S6 (docs/dsp-spec.md 7.2). Reference signals come from gen/generators.py.
Registered into MEASUREMENTS by measure.py. Level reading (controller ruling 3, owner confirmation pending):
"dB" is peak level, as in gen/REVIEW.md. CLI kinds: synthvoices = pre-filter, synth = voices + filter,
synthfilter = the filter alone over the scenario's input audio."""
import math

import numpy as np

from lib.measure import Context, gen
from lib.pads_measure import RATES, _band_gain_db, _crossing_frequency

OSC1_SINE = {"synth1_osc1_wave": 2, "synth1_sustain": 1.0, "synth1_attack": 1.0}


def _synth_render(ctx: Context, name, fs, kind, params, midi, seconds, input_audio=None, blocks=(512,)):
    """Renders synth 1; midi = (sample, note, on). Returns the left channel as float64."""
    scenario = {"sampleRate": fs, "blockSizes": list(blocks), "lengthSamples": int(round(seconds * fs)), "device": kind,
                "deviceIndex": 1, "params": params,
                "midi": [{"sample": int(s), "note": n, "velocity": 100, "on": on} for s, n, on in midi]}
    out, _ = ctx.render(name, scenario, input_audio)
    return out[:, 0].astype(np.float64)


def _db(x):
    return 20 * math.log10(x)


def s1(ctx):
    cases = (("note69", {}, 440.0), ("oct-1", {"synth1_osc1_octave": -1}, 220.0),
             ("det+7", {"synth1_osc1_detune": 7}, 440.0 * 2 ** (7 / 1200)))
    worst, rows = 0.0, []
    for fs in RATES:
        for tag, extra, want in cases:
            y = _synth_render(ctx, f"S1_{fs}_{tag}", fs, "synthvoices", {**OSC1_SINE, **extra}, [(0, 69, True)], 1.3)
            cents = 1200 * math.log2(_crossing_frequency(y, fs, 0.2, 1.2) / want)
            worst = max(worst, abs(cents))
            rows.append(f"{fs // 1000 if fs % 1000 == 0 else fs / 1000:g}k/{tag}={cents:+.4f}c")
    return "max_err=%.4f cent [%s]" % (worst, " ".join(rows)), worst <= 0.1, "440, 220, 440 x 2^(7/1200) +- 0.1 cent"


def _worst_spur_dbc(y, fs, f0, n=2 ** 18):
    """Largest peak outside the harmonics of f0, 20 Hz - 20 kHz, relative to the fundamental (4-term Blackman-Harris)."""
    seg = y[int(0.5 * fs):int(0.5 * fs) + n]
    m = np.arange(n)
    w = (0.35875 - 0.48829 * np.cos(2 * np.pi * m / n) + 0.14128 * np.cos(4 * np.pi * m / n)
         - 0.01168 * np.cos(6 * np.pi * m / n))
    mag = np.abs(np.fft.rfft(seg * w))
    hz = fs / n
    carrier = mag[max(0, int(round(f0 / hz)) - 5):int(round(f0 / hz)) + 6].max()
    keep = np.zeros(len(mag), bool)
    keep[int(math.ceil(20 / hz)):int(20000 / hz) + 1] = True
    for k in range(1, int(fs / 2 / f0) + 1):
        c = int(round(k * f0 / hz))
        keep[max(0, c - 6):c + 7] = False
    return _db(float(mag[keep].max()) / float(carrier))


def s2(ctx):
    fs, worst = 48000, {}
    for wave, name in ((0, "saw"), (1, "square")):
        worst[name] = (-999.0, -1)
        for note in range(0, 85):
            y = _synth_render(ctx, f"S2_{name}_{note}", fs, "synthvoices", {"synth1_osc1_wave": wave, "synth1_sustain": 1.0,
                                                                              "synth1_attack": 1.0}, [(0, note, True)], 6.1)
            dbc = _worst_spur_dbc(y, fs, 440.0 * 2 ** ((note - 69) / 12))
            if dbc > worst[name][0]:
                worst[name] = (dbc, note)
    text = " ".join(f"{k}: worst {v[0]:.1f} dBc at note {v[1]}" for k, v in worst.items())
    return text + " (notes 0-84)", all(v[0] <= -50.0 for v in worst.values()), "<= -50 dBc"


def _line(y, s, idx):
    """Least-squares slope and intercept of the envelope estimate y/(0.25 s) over idx, using samples with |s| > 0.5."""
    i = idx[np.abs(s[idx]) > 0.5]
    return np.polyfit(i, y[i] / (0.25 * s[i]), 1)


def s3(ctx):
    params = {**OSC1_SINE, "synth1_attack": 480, "synth1_decay": 210, "synth1_sustain": 0.7, "synth1_release": 350}
    rows, ok = [], True
    for fs in RATES:
        a, d, r = round(0.48 * fs), round(0.21 * fs), round(0.35 * fs)
        off = int(1.3 * fs)
        y = _synth_render(ctx, f"S3_{fs}", fs, "synthvoices", params, [(0, 69, True), (off, 69, False)], 1.3 + 0.35 + 0.1)
        s = np.sin(2 * np.pi * 440.0 * np.arange(len(y)) / fs)
        sl, _ = _line(y, s, np.arange(int(0.1 * a), int(0.9 * a)))
        a_meas = 1.0 / sl
        sustain_idx = np.arange(a + d + int(0.1 * fs), off - int(0.1 * fs))
        sustain = float(np.mean(y[sustain_idx[np.abs(s[sustain_idx]) > 0.5]] / (0.25 * s[sustain_idx[np.abs(s[sustain_idx]) > 0.5]])))
        sl, _ = _line(y, s, np.arange(a + int(0.1 * d), a + int(0.9 * d)))
        d_meas = (1.0 - sustain) / -sl
        sl, _ = _line(y, s, np.arange(off + int(0.1 * r), off + int(0.9 * r)))
        r_meas = sustain / -sl
        good = abs(a_meas - a) <= 1 and abs(d_meas - d) <= 1 and abs(r_meas - r) <= 1 and abs(sustain - 0.7) <= 0.001
        ok &= good
        rows.append(f"{fs}: attack={a_meas:.2f}(want {a}) decay={d_meas:.2f}(want {d}) release={r_meas:.2f}(want {r}) sustain={sustain:.5f}")
    return " | ".join(rows), ok, "each round(t fs) +- 1; sustain 0.700 +- 0.001"


def s4(ctx):
    rows, ok = [], True
    for fs in RATES:
        params = {**OSC1_SINE, "synth1_cutoff": 20000, "synth1_filter": 0}
        full = _synth_render(ctx, f"S4_{fs}", fs, "synth", params, [(0, 69, True)], 0.6)
        pre = _synth_render(ctx, f"S4_{fs}_pre", fs, "synthvoices", params, [(0, 69, True)], 0.6)
        level, level_pre = _db(float(np.max(np.abs(full[int(0.3 * fs):])))), _db(float(np.max(np.abs(pre[int(0.3 * fs):]))))
        ok &= abs(level + 12.0) <= 0.3
        rows.append(f"{fs}: with filter={level:+.3f} dB (pre-filter {level_pre:+.3f} dB)")
    return " | ".join(rows) + " [dB read as peak, owner confirmation pending]", ok, "-12.0 +- 0.3 dB"


def _s5_fcs(fs):
    return sorted({100.0, 200.0, 500.0, 1000.0, 2000.0, fs / 20})


def _ladder_model_db(f, fc, fs):
    """Independent model of the synth filter at resonance 0 (amendment 4, corrected), as a linear system in z,
    from the filter's documented structure (juce_LadderFilter.cpp:134-153, h:134-135) and no code of ours:
      pole       a = exp(-2 pi fc / fs) (the cutoff mapping, cpp:169 and h:134: exactly the spec's wording)
      stage      S(z) = (b0 + b1 z^-1) / (1 - a z^-1), b0 = 0.76923 (1 - a), b1 = 0.23077 (1 - a): unity at DC
      loop       four stages in series; the fourth stage's PREVIOUS output (one-sample delay) is fed back with
                 strength K = 4 x 0.1 = 0.4 (resonance 0 still maps to 0.1, h:135); the input is raised by K/2
                 (the LPF24 compensation, cpp:63, 0.5) so the passband stays near unity
      output     1.2 x the fourth stage (LPF24 tap)
      T(z)       = 1.2 (1 + K/2) S^4 / (1 + K z^-1 S^4)
    The drive-1.0 saturation is linear to within 0.01 dB at -30 dBFS and is left out."""
    a = math.exp(-2 * math.pi * fc / fs)
    g = 1.0 - a
    zi = np.exp(-2j * math.pi * f / fs)
    stage = (0.76923076923 * g + 0.23076923076 * g * zi) / (1.0 - a * zi)
    k = 0.4
    t = 1.2 * (1.0 + k / 2.0) * stage ** 4 / (1.0 + k * zi * stage ** 4)
    return 20 * math.log10(abs(t))


def s5(ctx):
    rows, ok = [], True
    for fs in RATES:
        sweep = gen.log_sweep(10, fs, -30.0)
        ref = sweep.astype(np.float32).astype(np.float64)
        for fc in _s5_fcs(fs):
            y = _synth_render(ctx, f"S5_{fs}_{int(fc)}", fs, "synthfilter",
                              {"synth1_cutoff": fc, "synth1_resonance": 0.0, "synth1_filter": 0}, [], 10.0, sweep)
            g_fc = _band_gain_db(y, ref, fs, fc, 0.05)
            m_fc = _ladder_model_db(fc, fc, fs)
            ok &= abs(g_fc - m_fc) <= 1.5
            text = f"{fs}/{fc:g}Hz fc={g_fc:+.2f}(model {m_fc:+.2f})"
            if fc / 8 * 2 ** -0.05 >= 20.0:
                g_low, m_low = _band_gain_db(y, ref, fs, fc / 8, 0.05), _ladder_model_db(fc / 8, fc, fs)
                ok &= abs(g_low - m_low) <= 0.3
                text += f" fc/8={g_low:+.2f}(model {m_low:+.2f})"
            else:
                text += " fc/8=n/m(<20Hz)"
            if 8 * fc * 2 ** 0.05 <= 20000.0 and 8 * fc < fs / 2:
                slope = _band_gain_db(y, ref, fs, 8 * fc, 0.05) - _band_gain_db(y, ref, fs, 4 * fc, 0.05)
                m_slope = _ladder_model_db(8 * fc, fc, fs) - _ladder_model_db(4 * fc, fc, fs)
                ok &= abs(slope - m_slope) <= 2.0
                text += f" slope={slope:+.2f}(model {m_slope:+.2f})"
            else:
                text += " slope=n/m(>20kHz)"
            rows.append(text)
    return " ".join(rows), ok, "vs independent ladder model: fc/8 +-0.3 dB; fc +-1.5 dB; slope 4fc->8fc +-2 dB/oct; n/m = not measurable"


def s6(ctx):
    rows, ok = [], True
    for fs in RATES:
        t0 = int(0.6 * fs)
        midi = [(int(0.1 * fs), 60 + i, True) for i in range(8)] + [(t0, 68, True)]
        y = _synth_render(ctx, f"S6_{fs}", fs, "synthvoices", OSC1_SINE, midi, 0.8)
        around = float(np.max(np.abs(np.diff(y[t0 - int(0.005 * fs):t0 + int(0.005 * fs)]))))
        before = float(np.max(np.abs(np.diff(y[t0 - int(0.1 * fs):t0]))))
        ok &= around <= before
        rows.append(f"{fs}: max step around steal={around:.5f} before(100ms)={before:.5f}")
    return " | ".join(rows) + " [click test C1: deferred to Task 13]", ok, "step at the steal not larger than the preceding 100 ms"


SYNTH_MEASUREMENTS = {"S1": s1, "S2": s2, "S3": s3, "S4": s4, "S5": s5, "S6": s6}
