"""Linear effect measurements E1-E11 and E16 (docs/dsp-spec.md 3.3, 7.2). Reference signals come from
gen/generators.py. Registered into MEASUREMENTS by measure.py.

Each scenario drives effect slot 1 alone (design 6.10 item 2) with mix 100 %, so the engine's own output is
measured; E16 is the one test of the mix. p-values are normalised 0..1; the inverse mappings below are written
from the spec tables (3.3.x), not from the engine code: linear, log (lo x (hi/lo)^p), and the Ratio's
"mid 4" skew (value 4 at p = 0.5)."""
import functools
import math

import numpy as np

from lib.measure import Context, gen
from lib.pads_measure import RATES

EQ, COMP, DELAY, REVERB, CHORUS, PHASER, DRIVE, LIMITER = range(8)
BPM = 92.0


def _lin(v, lo, hi):
    return (v - lo) / (hi - lo)


def _log(v, lo, hi):
    return math.log(v / lo) / math.log(hi / lo)


def _ratio_p(r):
    """Ratio 1 ... 20 with value 4 at p = 0.5 (spec 3.3.2): r = 1 + 19 p^(1/s), s = ln 0.5 / ln(3/19)."""
    s = math.log(0.5) / math.log(3.0 / 19.0)
    return ((r - 1.0) / 19.0) ** s


@functools.lru_cache(maxsize=None)
def _white(seconds, fs):
    return gen.white_noise(seconds, fs)


def _stereo(x):
    x = np.asarray(x, np.float32)
    return np.stack([x, x], axis=1)


def _fx_render(ctx: Context, name, fs, kind, p, audio, mix=100.0, length=None, changes=(), blocks=(512,)):
    """Slot 1 of `kind` with p = {index: normalised value}; returns (output float64 (n, 2), report)."""
    params = {"fx1_type": kind, "fx1_mix": mix}
    params.update({f"fx1_p{i}": float(v) for i, v in p.items()})
    scenario = {"sampleRate": fs, "blockSizes": list(blocks), "lengthSamples": int(length or len(audio)), "device": "fx",
                "deviceIndex": 1, "params": params, "hostClock": {"bpm": BPM},
                "paramChanges": [{"sample": int(s), "id": i, "value": float(v)} for s, i, v in changes]}
    out, report = ctx.render(name, scenario, _stereo(audio))
    return out.astype(np.float64), report


def _dbfs(x):
    return 20 * math.log10(x) if x > 0 else -math.inf


def _transfer_db(y, x, fs, f_hi):
    """|Y/X| in dB per FFT bin, 20 Hz ... f_hi; x and y are zero-padded so the linear convolution fits."""
    n = len(y)
    f = np.fft.rfftfreq(n, 1.0 / fs)
    h = np.fft.rfft(y, n) / np.fft.rfft(x, n)
    sel = (f >= 20.0) & (f <= f_hi)
    return f[sel], 20 * np.log10(np.abs(h[sel]))


def _sweep_padded(fs):
    """G1 as the engine sees it (float32), plus 1 s of silence so filter tails are captured."""
    sweep = gen.log_sweep(10, fs)
    return sweep, np.concatenate([sweep.astype(np.float32).astype(np.float64), np.zeros(fs)])


def _rate_tag(fs):
    return f"{fs / 1000:g}k"


# ---- E1, E2: EQ ----

def e1(ctx):
    rows, worst = [], -math.inf
    for fs in RATES:
        x = _white(5, fs)
        y, _ = _fx_render(ctx, f"E1_{fs}", fs, EQ, {1: 0.5, 3: 0.5, 5: 0.5}, x)
        d = _dbfs(float(np.max(np.abs(y - x.astype(np.float32)[:, None]))))
        worst = max(worst, d)
        rows.append(f"{_rate_tag(fs)}={d:.1f}")
    return f"max |y - x| worst {worst:.1f} dBFS [{' '.join(rows)}]", worst <= -120.0, "<= -120 dBFS"


EQ_BANDS = (  # (name, gain p-index, freq p-index, lo, hi, Q, kind) from spec 3.3.1
    ("low", 1, 2, 20.0, 500.0, 0.707, "lowshelf"),
    ("mid", 3, 4, 200.0, 8000.0, 1.0, "peak"),
    ("high", 5, 6, 2000.0, 18000.0, 0.707, "highshelf"),
)


def _rbj_db(f, fs, f0, gain_db, q, kind):
    """Magnitude of one RBJ Audio EQ Cookbook biquad (R. Bristow-Johnson) at frequencies f, in dB.
    A = 10^(gain/40), w0 = 2 pi f0 / Fs, alpha = sin(w0) / (2 Q); shelves use 2 sqrt(A) alpha."""
    a_ = 10 ** (gain_db / 40)
    w0 = 2 * math.pi * f0 / fs
    c, alpha = math.cos(w0), math.sin(w0) / (2 * q)
    k = 2 * math.sqrt(a_) * alpha
    if kind == "peak":
        b = (1 + alpha * a_, -2 * c, 1 - alpha * a_)
        a = (1 + alpha / a_, -2 * c, 1 - alpha / a_)
    elif kind == "lowshelf":
        b = (a_ * ((a_ + 1) - (a_ - 1) * c + k), 2 * a_ * ((a_ - 1) - (a_ + 1) * c), a_ * ((a_ + 1) - (a_ - 1) * c - k))
        a = ((a_ + 1) + (a_ - 1) * c + k, -2 * ((a_ - 1) + (a_ + 1) * c), (a_ + 1) + (a_ - 1) * c - k)
    else:
        b = (a_ * ((a_ + 1) + (a_ - 1) * c + k), -2 * a_ * ((a_ - 1) + (a_ + 1) * c), a_ * ((a_ + 1) + (a_ - 1) * c - k))
        a = ((a_ + 1) - (a_ - 1) * c + k, 2 * ((a_ - 1) - (a_ + 1) * c), (a_ + 1) - (a_ - 1) * c - k)
    zi = np.exp(-1j * 2 * np.pi * np.asarray(f) / fs)
    h = (b[0] + b[1] * zi + b[2] * zi ** 2) / (a[0] + a[1] * zi + a[2] * zi ** 2)
    return 20 * np.log10(np.abs(h))


def e2(ctx):
    """Each band at +-18 dB at its lowest, geometric-middle and highest frequency; the other bands at 0 dB."""
    rows, worst = [], 0.0
    for fs in RATES:
        _, x = _sweep_padded(fs)
        f_hi = min(0.45 * fs, 20000.0)  # G1 ends at 20 kHz: above it is not measurable
        rate_worst = 0.0
        for name, gp, fp, lo, hi, q, kind in EQ_BANDS:
            hi_eff = min(hi, 0.45 * fs)
            for f0 in (lo, math.sqrt(lo * hi_eff), hi_eff):
                for g in (-18.0, 18.0):
                    p = {1: 0.5, 3: 0.5, 5: 0.5, 2: _log(120, 20, 500), 4: _log(1000, 200, 8000), 6: _log(8000, 2000, 18000)}
                    p[gp], p[fp] = _lin(g, -18, 18), _log(f0, lo, hi)
                    y, _ = _fx_render(ctx, f"E2_{fs}_{name}_{int(f0)}_{int(g)}", fs, EQ, p, x)
                    f, meas = _transfer_db(y[:, 0], x, fs, f_hi)
                    err = float(np.max(np.abs(meas - _rbj_db(f, fs, f0, g, q, kind))))
                    rate_worst = max(rate_worst, err)
        worst = max(worst, rate_worst)
        rows.append(f"{_rate_tag(fs)}={rate_worst:.2e}")
    return (f"max |measured - RBJ| {worst:.2e} dB, 20 Hz ... min(0.45 fs, 20 kHz) [{' '.join(rows)}]",
            worst <= 0.1, "+- 0.1 dB, 20 Hz ... 0.45 fs (above 20 kHz not measurable: G1 ends there)")


# ---- E3: compressor ----

def _peak_ballistics(x, fs, attack_ms, release_ms):
    """Independent model of the compressor's peak detector (spec amendment 5), as mathematics:
    e[n] = |x[n]| + c (e[n-1] - |x[n]|), e[-1] = 0, with c = exp(-2 pi 1000 / (t_ms fs)) and t_ms the attack
    time while |x[n]| > e[n-1], the release time otherwise."""
    c_attack = math.exp(-2 * math.pi * 1000.0 / (attack_ms * fs))
    c_release = math.exp(-2 * math.pi * 1000.0 / (release_ms * fs))
    env, e = np.empty(len(x)), 0.0
    for i, a in enumerate(np.abs(x).tolist()):
        e = a + (c_attack if a > e else c_release) * (e - a)
        env[i] = e
    return env


def e3(ctx):
    """Amendment 5: per step, the detector level d is the model's mean level over the measured samples (the
    last 500 ms). The static curve at d gives the gain the compressor applies there, curve(d) - d, which is 0
    below T and (1/R - 1)(d - T) above it; expected output = the step's sine peak + that gain. Measured =
    output sine peak over the same samples."""
    t, r, attack, release = -18.0, 4.0, 10.0, 1000.0
    p = {1: _lin(t, -60, 0), 2: _ratio_p(r), 3: _log(attack, 0.1, 100), 4: _log(release, 10, 1000), 5: 0.0}
    rows, worst = [], 0.0
    for fs in RATES:
        x = gen.bursts(fs)
        y, _ = _fx_render(ctx, f"E3_{fs}", fs, COMP, p, x)
        env = _peak_ballistics(x.astype(np.float32).astype(np.float64), fs, attack, release)
        steps = []
        for i, level in enumerate(gen.BURST_DB):
            seg = slice(i * fs + fs // 2, (i + 1) * fs)
            d = _dbfs(float(np.mean(env[seg])))
            want = level + (0.0 if d < t else (1.0 / r - 1.0) * (d - t))
            meas = _dbfs(float(np.max(np.abs(y[seg, 0]))))
            worst = max(worst, abs(meas - want))
            steps.append(f"{level:+d}:d={d:+.3f},exp={want:+.3f},meas={meas:+.3f},err={meas - want:+.4f}")
        rows.append(f"{_rate_tag(fs)}[{' '.join(steps)}]")
    return (f"max |measured - expected| {worst:.4f} dB {' '.join(rows)}", worst <= 0.2,
            "static curve at the modelled detector level (amendment 5) +- 0.2 dB (sine peak)")


# ---- E4, E5, E6: delay ----

DELAY_FREE = {1: _log(375, 1, 2000), 3: 1.0, 4: 0.0, 5: 0.0}  # free 375 ms, damping off (20 kHz), sync free, no ping-pong


def e4(ctx):
    rows, ok = [], True
    for fs in RATES:
        y, _ = _fx_render(ctx, f"E4_{fs}", fs, DELAY, {**DELAY_FREE, 2: 0.0}, gen.impulse(1, fs))
        pos, want = int(np.argmax(np.abs(y[:, 0]))), round(0.375 * fs)
        ok &= abs(pos - want) <= 1
        rows.append(f"{_rate_tag(fs)}={pos}(want {want})")
    return " ".join(rows), ok, "round(0.375 fs) +- 1 sample"


def e5(ctx):
    """Echo k's amplitude is the sum of the output over +-16 samples around k x 0.375 fs: at a rate where 0.375 fs
    is fractional (44.1 kHz) the interpolated echo spreads over a few samples, and the sum (its DC gain) is the
    amplitude; where it is a whole number the sum is the single sample."""
    rows, worst = [], 0.0
    for fs in RATES:
        d = 0.375 * fs
        y, _ = _fx_render(ctx, f"E5_{fs}", fs, DELAY, {**DELAY_FREE, 2: _lin(50, 0, 95)}, gen.impulse(2.2, fs))
        errs = []
        for k in range(1, 6):
            c = int(round(k * d))
            amp = float(np.sum(y[c - 16:c + 17, 0]))
            errs.append(_dbfs(abs(amp)) - _dbfs(0.5 ** (k - 1)))
        worst = max(worst, max(abs(e) for e in errs))
        rows.append(f"{_rate_tag(fs)}=[{' '.join(f'{e:+.1e}' for e in errs)}]")
    return f"echo 1-5 error dB worst {worst:.1e} {' '.join(rows)}", worst <= 0.1, "0.5^(k-1) +- 0.1 dB"


def e6(ctx):
    fs = 48000
    y, _ = _fx_render(ctx, "E6", fs, DELAY, {**DELAY_FREE, 2: 0.0, 4: 0.5}, gen.impulse(1, fs))
    pos = int(np.argmax(np.abs(y[:, 0])))
    return f"92 BPM 1/8 at 48k: echo at {pos}", abs(pos - 15652) <= 1, "15,652 +- 1 sample"


# ---- E7, E8, E9: reverb ----

REVERB_DEFAULT = {1: 0.5, 2: 0.5, 3: 1.0, 4: 0.0}  # room 0.5, damping 0.5, width 1, freeze off


def e7(ctx):
    rows, ok = [], True
    for fs in RATES:
        y, _ = _fx_render(ctx, f"E7_{fs}", fs, REVERB, REVERB_DEFAULT, gen.impulse(1, fs), length=int(20.5 * fs))
        bad = int(np.count_nonzero(~np.isfinite(y)))
        tail = _dbfs(float(np.max(np.abs(y[20 * fs:]))))
        early = _dbfs(float(np.max(np.abs(y[int(0.1 * fs):fs]))))  # guard: a reverb tail exists at all
        ok &= bad == 0 and tail <= -90.0 and early > -60.0
        rows.append(f"{_rate_tag(fs)}: tail={tail:.1f} dBFS (0.1-1 s: {early:.1f}) nan/inf={bad}")
    return " | ".join(rows), ok, "<= -90 dBFS from 20 s; no NaN or Inf (and a tail above -60 dBFS in 0.1-1 s)"


def e8(ctx):
    rows, worst = [], -math.inf
    for fs in RATES:
        x = _white(5, fs)
        y, _ = _fx_render(ctx, f"E8_{fs}", fs, REVERB, {**REVERB_DEFAULT, 3: 0.0}, x)
        d = _dbfs(float(np.max(np.abs(y[:, 0] - y[:, 1]))))
        wet = _dbfs(float(np.max(np.abs(y[:, 0] - x.astype(np.float32)))))  # guard: the output is the reverb's
        worst = max(worst, d if wet > -60.0 else math.inf)
        rows.append(f"{_rate_tag(fs)}={d:.1f} (|y - x| {wet:.1f})")
    return (f"max |L - R| worst {worst:.1f} dBFS [{' '.join(rows)}]", worst <= -120.0,
            "<= -120 dBFS (and the output differs from the input by more than -60 dBFS)")


def e9(ctx):
    """G5 for 2 s, then freeze on and the input silent. RMS of both channels in ten 1 s windows from 2.1 s,
    each within +-0.5 dB of the first."""
    rows, worst = [], 0.0
    for fs in RATES:
        y, _ = _fx_render(ctx, f"E9_{fs}", fs, REVERB, REVERB_DEFAULT, gen.pink_noise(2, fs), length=int(12.2 * fs),
                          changes=[(2 * fs, "fx1_p4", 1.0)])
        start = int(2.1 * fs)
        levels = [_dbfs(math.sqrt(float(np.mean(y[start + k * fs:start + (k + 1) * fs] ** 2)))) for k in range(10)]
        dev = max(abs(v - levels[0]) for v in levels) if math.isfinite(levels[0]) else math.inf
        worst = max(worst, dev)
        rows.append(f"{_rate_tag(fs)}: first={levels[0]:.2f} dB dev={dev:.4f}")
    return " | ".join(rows), worst <= 0.5, "constant +- 0.5 dB over 10 s"


# ---- E10: chorus, E11: phaser ----

def e10(ctx):
    rows, ok = [], True
    p = {1: _log(1.0, 0.01, 10), 2: 0.0, 3: _lin(7, 1, 30), 4: _lin(0, -0.95, 0.95)}
    for fs in RATES:
        y, _ = _fx_render(ctx, f"E10_{fs}", fs, CHORUS, p, gen.impulse(1, fs))
        pos, want = int(np.argmax(np.abs(y[:, 0]))), round(0.007 * fs)
        ok &= abs(pos - want) <= 1
        rows.append(f"{_rate_tag(fs)}={pos}(want {want})")
    return " ".join(rows), ok, "round(0.007 fs) +- 1 sample"


def e11(ctx):
    rows, worst = [], 0.0
    p = {1: _log(0.5, 0.01, 10), 2: 0.0, 3: _log(1000, 100, 5000), 4: _lin(0, -0.95, 0.95)}
    for fs in RATES:
        _, x = _sweep_padded(fs)
        y, _ = _fx_render(ctx, f"E11_{fs}", fs, PHASER, p, x)
        _, meas = _transfer_db(y[:, 0], x, fs, min(0.45 * fs, 20000.0))
        dev = float(np.max(np.abs(meas)))
        moved = _dbfs(float(np.max(np.abs(y[:, 0] - x))))  # guard: the all-pass chain shifts phase, so y != x
        worst = max(worst, dev if moved > -60.0 else math.inf)
        rows.append(f"{_rate_tag(fs)}={dev:.5f} (|y - x| {moved:.1f})")
    return (f"max |magnitude| {worst:.5f} dB, 20 Hz ... 20 kHz [{' '.join(rows)}]", worst <= 0.01,
            "flat +- 0.01 dB (and the phase moves: |y - x| above -60 dBFS)")


# ---- E12-E14: drive (spec 3.3.7) ----
# p1 drive 0 ... +36 dB linear, p2 tone 1 ... 20 kHz log (20 kHz = off), p3 trim -24 ... +6 dB linear.
# A row that does not set a value uses the Drive defaults of the spec table: +12 dB, 12 kHz, -6 dB.

def _drive_p(drive_db=12.0, tone_hz=12000.0, trim_db=-6.0):
    return {1: _lin(drive_db, 0, 36), 2: _log(tone_hz, 1000, 20000), 3: _lin(trim_db, -24, 6)}


def _tone(y, f, fs):
    """Complex amplitude of the f component of y (peak units): 2/N sum y e^(-j w n). Callers pass a whole number
    of periods (0.5 s holds one for 100 Hz and 1 kHz at every test rate), so other harmonics do not leak in."""
    n = np.arange(len(y))
    return 2.0 * np.sum(np.asarray(y, np.float64) * np.exp(-2j * np.pi * f * n / fs)) / len(y)


def _phase_delay(x, y, f, fs):
    """Delay of y against x at frequency f, in samples: D with Y = X e^(-j w D), taken in [-P/4, 3P/4) for the
    period P = fs / f (a delay just under a whole sample must not wrap to a whole period)."""
    w, period = 2 * np.pi * f / fs, fs / f
    return float((-np.angle(_tone(y, f, fs) / _tone(x, f, fs)) / w + period / 4) % period - period / 4)


def e12(ctx):
    """G2 1 kHz at -40 dBFS, 1 s, drive 0 dB, trim 0, tone off. Gain = |fundamental out / in| over the last 0.5 s.
    Latency: the 1 kHz phase delay, rounded to whole samples, against the slot's reported latency (decision 6.10
    item 2). Guard: at drive +12 dB the small-signal gain is above +6 dB, so a pass-through cannot pass."""
    rows, ok = [], True
    for fs in RATES:
        x = gen.sine(1000, -40, 1.0, fs).astype(np.float32).astype(np.float64)
        tail = slice(fs // 2, fs)
        y, report = _fx_render(ctx, f"E12_{fs}", fs, DRIVE, _drive_p(0.0, 20000.0, 0.0), x)
        gain = _dbfs(abs(_tone(y[tail, 0], 1000, fs) / _tone(x[tail], 1000, fs)))
        lat, d = int(report["latencySamples"]), _phase_delay(x[tail], y[tail, 0], 1000, fs)
        g12, _ = _fx_render(ctx, f"E12_{fs}_guard", fs, DRIVE, _drive_p(12.0, 20000.0, 0.0), x)
        guard = _dbfs(abs(_tone(g12[tail, 0], 1000, fs) / _tone(x[tail], 1000, fs)))
        ok &= abs(gain) <= 0.05 and round(d) == lat and guard > 6.0
        rows.append(f"{_rate_tag(fs)}: gain={gain:+.4f} dB latency reported={lat} measured={d:.3f} (rounded {round(d)})"
                    f" guard(+12 dB)={guard:+.2f} dB")
    return " | ".join(rows), ok, "0 +- 0.05 dB; measured = reported +- 0 samples (and +12 dB drive gives > +6 dB)"


DRIVE_LEVELS = list(range(-40, 1, 2))  # -40 ... 0 dBFS in 2 dB steps


def _drive_model(x, drive_db, trim_db):
    """The spec formula, in Python: y = tanh(g x) x trim, g and trim from dB."""
    return np.tanh(10 ** (drive_db / 20) * x) * 10 ** (trim_db / 20)


def e13(ctx):
    """G2 100 Hz, 1 s per level from -40 to 0 dBFS in 2 dB steps, drive +12 dB, trim at its default (-6 dB), tone
    off (p2 = 1), so the formula is the whole signal path and the comparison is exact by construction. Over the last
    0.5 s of each level, the output's fundamental and RMS against the same quantities of tanh(g x) x trim computed
    here from the input."""
    rows, worst = [], 0.0
    for fs in RATES:
        x = np.concatenate([gen.sine(100, db, 1, fs) for db in DRIVE_LEVELS]).astype(np.float32).astype(np.float64)
        y, _ = _fx_render(ctx, f"E13_{fs}", fs, DRIVE, _drive_p(12.0, 20000.0), x)
        m = _drive_model(x, 12.0, -6.0)
        steps = []
        for i, db in enumerate(DRIVE_LEVELS):
            seg = slice(i * fs + fs // 2, (i + 1) * fs)
            yseg = y[seg, 0]
            fund = _dbfs(abs(_tone(yseg, 100, fs))) - _dbfs(abs(_tone(m[seg], 100, fs)))
            rms = _dbfs(math.sqrt(float(np.mean(yseg ** 2)))) - _dbfs(math.sqrt(float(np.mean(m[seg] ** 2))))
            worst = max(worst, abs(fund), abs(rms))
            steps.append(f"{db:+d}:fund={fund:+.1e},rms={rms:+.1e}")
        rows.append(f"{_rate_tag(fs)}[{' '.join(steps)}]")
    return (f"max |output - tanh(g x) trim| {worst:.2e} dB {' '.join(rows)}", worst <= 0.2,
            "+- 0.2 dB (fundamental and RMS per level)")


def _largest_spur(y, fs, tone_hz):
    """Rectangular window over a whole number of periods of every product (1 s at 48 kHz: 1 Hz bins); amplitude
    in dBFS per bin; the largest below fs/2 other than the tone's bin +- 2. Returns (dBFS, Hz, tone dBFS)."""
    spec = np.abs(np.fft.rfft(y)) / len(y)
    spec[1:] *= 2.0
    f = np.fft.rfftfreq(len(y), 1.0 / fs)
    tone = int(round(tone_hz * len(y) / fs))
    mask = (f < fs / 2) & (np.abs(np.arange(len(f)) - tone) > 2)
    i = int(np.argmax(np.where(mask, spec, 0.0)))
    return _dbfs(float(spec[i])), float(f[i]), _dbfs(float(spec[tone]))


def _p_text(p):
    return " ".join(f"p{i}={v:.6f}" for i, v in sorted(p.items()))


def e14(ctx):
    """48 kHz, G2 15 kHz at -1 dBFS for 2 s, drive +12 dB; the controls the row does not name at their spec 3.3.7
    defaults: tone 12 kHz, trim -6 dB (pass mark). The last 1 s is analysed. Also shown, not scored: trim 0 (tone
    12 kHz), and trim 0 with the tone filter off. Guard: the 15 kHz level out differs from the -1 dBFS in by more
    than 0.5 dB, so a pass-through cannot pass."""
    fs = 48000
    x = gen.sine(15000, -1, 2, fs)
    cases = (("pass mark: drive +12 dB, tone 12 kHz, trim -6 dB", _drive_p(12.0)),
             ("info: drive +12 dB, tone 12 kHz, trim 0 dB", _drive_p(12.0, 12000.0, 0.0)),
             ("info: drive +12 dB, tone off, trim 0 dB", _drive_p(12.0, 20000.0, 0.0)))
    rows, ok = [], True
    for k, (label, p) in enumerate(cases):
        spur, at, tone = _largest_spur(_fx_render(ctx, f"E14_{k}", fs, DRIVE, p, x)[0][fs:, 0], fs, 15000)
        if k == 0:
            ok = spur <= -60.0 and abs(tone + 1.0) > 0.5
        rows.append(f"{label} [{_p_text(p)}]: largest spur {spur:.1f} dBFS at {at:.0f} Hz (15 kHz out {tone:.1f} dBFS)")
    return " | ".join(rows), ok, "<= -60 dBFS below 24 kHz other than 15 kHz (first case)"


# ---- E15: effect limiter (spec 3.3.8) ----

def e15(ctx):
    """Threshold -6 dB, release 100 ms (default). Input: G6 up to +24 dBFS (gen.bursts(fs, 24), amendment 7).
    Output sample peak over the whole render. Gain at -40 dBFS: G2 1 kHz at -40 dBFS for 1 s, |fundamental out / in| over
    the last 0.5 s (G6 has no -40 dBFS step; its -42 and -39 dBFS steps are shown)."""
    p = {1: _lin(-6, -24, 0), 2: _log(100, 1, 1000)}
    rows, ok = [], True
    for fs in RATES:
        x = gen.bursts(fs, 24)
        y, _ = _fx_render(ctx, f"E15_{fs}", fs, LIMITER, p, x)
        peak = _dbfs(float(np.max(np.abs(y))))
        near = []
        for db in (-42, -39):
            k = gen.burst_levels(24).index(db)
            seg = slice(k * fs + fs // 2, (k + 1) * fs)
            near.append(f"{db}:{_dbfs(abs(_tone(y[seg, 0], 1000, fs) / _tone(x[seg], 1000, fs))):+.3f}")
        s = gen.sine(1000, -40, 1, fs).astype(np.float32).astype(np.float64)
        ys, _ = _fx_render(ctx, f"E15_{fs}_gain", fs, LIMITER, p, s)
        tail = slice(fs // 2, fs)
        gain = _dbfs(abs(_tone(ys[tail, 0], 1000, fs) / _tone(s[tail], 1000, fs)))
        ok &= peak <= 0.0 and abs(gain - 9.75) <= 0.1
        rows.append(f"{_rate_tag(fs)}: peak={peak:+.4f} dBFS gain(-40)={gain:+.4f} dB (G6 steps {' '.join(near)})")
    return " | ".join(rows), ok, "<= 0 dBFS; +9.75 +- 0.1 dB"


# ---- E16: mix 0 on every built kind ----

def e16(ctx):
    """Every kind with an engine (0-7), slot defaults, mix 0: output minus the input delayed by the
    slot's reported latency. Guard, per kind: at mix 100 the same kind audibly changes the signal
    (|y - x| peak above -60 dBFS), so a missing engine cannot pass; the EQ gets p1 = 1 (+18 dB low shelf)
    because its defaults are neutral."""
    rows, worst = [], -math.inf
    for fs in RATES:
        x = _white(2, fs).astype(np.float32).astype(np.float64)
        for kind in range(8):
            y, report = _fx_render(ctx, f"E16_{fs}_{kind}", fs, kind, {}, x, mix=0.0)
            lat = int(report["latencySamples"])
            d = _dbfs(float(np.max(np.abs(y[lat:, :] - x[:len(x) - lat, None]))))
            wet, _ = _fx_render(ctx, f"E16_{fs}_{kind}_wet", fs, kind, {1: 1.0} if kind == EQ else {}, x, mix=100.0)
            change = _dbfs(float(np.max(np.abs(wet - x[:, None]))))
            worst = max(worst, d if change > -60.0 else math.inf)
            rows.append(f"{_rate_tag(fs)}/{kind}={d:.1f}(lat {lat}, wet change {change:.1f})")
    return (f"worst {worst:.1f} dBFS [{' '.join(rows)}]", worst <= -120.0,
            "<= -120 dBFS after the slot latency (and at mix 100 each kind changes the signal by more than -60 dBFS)")


FX_MEASUREMENTS = {"E1": e1, "E2": e2, "E3": e3, "E4": e4, "E5": e5, "E6": e6, "E7": e7, "E8": e8, "E9": e9,
                   "E10": e10, "E11": e11, "E12": e12, "E13": e13, "E14": e14, "E15": e15, "E16": e16}
