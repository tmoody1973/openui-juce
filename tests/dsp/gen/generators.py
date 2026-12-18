"""Reference test signals G1-G10 (docs/dsp-spec.md section 7.1). NumPy only; independent of the code under test.
All functions return float64 mono arrays; make_all.py converts to float32 WAV (stereo = identical channels where the spec says so)."""
import math
import sys

import numpy as np

MASK64 = (1 << 64) - 1
PCG_MULT = 6364136223846793005
SPEC_SEED, SPEC_STREAM = 0x853c49e6748fea9b, 0xda3e39cb94b95bdb

class Pcg32:
    """O'Neill's PCG32 (XSH-RR), pcg32_srandom_r(seed, stream)."""
    def __init__(self, seed, stream):
        self.state, self.inc = 0, ((stream << 1) | 1) & MASK64
        self.next_u32()
        self.state = (self.state + seed) & MASK64
        self.next_u32()

    def next_u32(self):
        old = self.state
        self.state = (old * PCG_MULT + self.inc) & MASK64
        xs = (((old >> 18) ^ old) >> 27) & 0xFFFFFFFF
        rot = old >> 59
        return ((xs >> rot) | (xs << ((-rot) & 31))) & 0xFFFFFFFF

def _scale_rms(x, dbfs):
    x = np.asarray(x, np.float64)
    return x * (10 ** (dbfs / 20) / math.sqrt(np.mean(x * x)))

def _white_raw(n):
    r = Pcg32(SPEC_SEED, SPEC_STREAM)
    return np.array([r.next_u32() / 2 ** 31 - 1.0 for _ in range(n)])  # uniform [-1, 1), exact

def white_noise(seconds, rate):  # G4
    return _scale_rms(_white_raw(int(round(seconds * rate))), -18.0)

def pink_noise(seconds, rate):  # G5: G4 through Kellet "refined", rescaled to -18 dBFS RMS
    w = white_noise(seconds, rate)
    b = [0.0] * 7
    out = np.empty_like(w)
    for i, x in enumerate(w.tolist()):
        b[0] = 0.99886 * b[0] + x * 0.0555179
        b[1] = 0.99332 * b[1] + x * 0.0750759
        b[2] = 0.96900 * b[2] + x * 0.1538520
        b[3] = 0.86650 * b[3] + x * 0.3104856
        b[4] = 0.55000 * b[4] + x * 0.5329522
        b[5] = -0.7616 * b[5] - x * 0.0168980
        out[i] = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + x * 0.5362
        b[6] = x * 0.115926
    return _scale_rms(out, -18.0)

def sweep_freq(t, seconds, f0=20.0, f1=20000.0):
    return f0 * (f1 / f0) ** (t / seconds)

def sweep_phase(t, seconds, f0=20.0, f1=20000.0):
    k = math.log(f1 / f0)
    return 2 * math.pi * f0 * seconds / k * (math.exp(k * t / seconds) - 1.0)

def log_sweep(seconds, rate, dbfs=-12.0, f0=20.0, f1=20000.0):  # G1
    t = np.arange(int(round(seconds * rate))) / rate
    k = math.log(f1 / f0)
    ph = 2 * math.pi * f0 * seconds / k * np.expm1(k * t / seconds)
    return 10 ** (dbfs / 20) * np.sin(ph)

def sine(freq, dbfs, seconds, rate):  # G2 (mono; peak level)
    n = np.arange(int(round(seconds * rate)))
    return 10 ** (dbfs / 20) * np.sin(2 * np.pi * freq * n / rate)

def impulse(seconds, rate):  # G3
    x = np.zeros(int(round(seconds * rate)))
    x[0] = 1.0
    return x

BURST_DB = list(range(-60, 19, 3))  # 27 levels

def burst_levels(top=18):  # G6 levels: -60 dBFS to `top` in 3 dB steps (+18 default; +24 for "up to +24", amendment 7)
    return list(range(-60, top + 1, 3))

def bursts(rate, top=18):  # G6: 1 kHz, phase 0 at each burst start, no fades, peak level
    return np.concatenate([sine(1000, db, 1, rate) for db in burst_levels(top)])

def g7_dc(rate=48000): return np.full(2 * rate, 0.5)
def g7_ramp(rate=48000): return np.linspace(-1.0, 1.0, rate)
def g7_click(rate=48000): return impulse(1, rate)

def silence(seconds, rate): return np.zeros(int(round(seconds * rate)))

def impulse_tail(rate):  # G9 second part: G3 (one sample) then 10 s of silence
    return np.concatenate([[1.0], silence(10, rate)])

def g10_mix(rate):  # G10 audio: 5 s of G5 + G3 every 500 ms + G1 compressed to 5 s (levels as in G1/G3/G5)
    n = 5 * rate
    x = pink_noise(5, rate) + log_sweep(5, rate)
    x[np.arange(0, n, rate // 2)] += 1.0
    return x

CHORD = [0, 4, 7, 12, 16, 19, 24, 28, 31]  # 9 notes

def g10_midi(rate):  # scenario "midi" events: {sample, channel, note, velocity, on}
    ev = []
    def add(t0, t1, ch, note, vel):
        ev.append({"sample": int(round(t0 * rate)), "channel": ch, "note": note, "velocity": vel, "on": True})
        ev.append({"sample": int(round(t1 * rate)), "channel": ch, "note": note, "velocity": 0, "on": False})
    for i in range(16):
        add(0.1 + 0.25 * i, 0.1 + 0.25 * i + 0.2, 1, 36 + i, 100)
    for ch, t0, root in ((2, 1.0, 48), (3, 2.0, 55), (4, 3.0, 60)):
        for k, off in enumerate(CHORD):
            add(t0, t0 + 1.5, ch, root + off, 80 + k)
    ev.sort(key=lambda e: (e["sample"], not e["on"], e["channel"], e["note"]))
    return {"sampleRate": rate, "lengthSamples": 5 * rate, "midi": ev}

# ---- self-checks (run: build/dev/dsp-venv/bin/python tests/dsp/gen/generators.py) ----
def _db(x): return 20 * np.log10(x)
def _rms_db(x): return _db(np.sqrt(np.mean(np.asarray(x, np.float64) ** 2)))

def _selfcheck():
    fails = []
    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" : " + detail if detail else ""))
        if not ok: fails.append(name)
    # PCG32: O'Neill's published pcg32-demo vector, pcg32_srandom_r(rng, 42u, 54u)
    want = [0xa15c02b7, 0x7b47f409, 0xba1d3330, 0x83d2f293, 0xbfa4784b, 0xcbed606e]
    r = Pcg32(42, 54); got = [r.next_u32() for _ in range(6)]
    check("PCG32 matches pcg32-demo vector", got == want, " ".join(f"{g:#010x}" for g in got))
    # G4 level, range, determinism
    g4 = white_noise(10, 48000)
    check("G4 RMS -18 dBFS +-0.01", abs(_rms_db(g4) + 18) <= 0.01, f"{_rms_db(g4):.4f}")
    check("G4 deterministic", np.array_equal(g4, white_noise(10, 48000)))
    g5 = pink_noise(10, 48000)
    check("G5 RMS -18 dBFS +-0.01", abs(_rms_db(g5) + 18) <= 0.01, f"{_rms_db(g5):.4f}")
    # G1 sweep
    f0 = sweep_freq(0.0, 10.0); f1 = sweep_freq(10.0, 10.0)
    check("G1 f(0) = 20 Hz +-0.01", abs(f0 - 20) <= 0.01, f"{f0}")
    check("G1 f(10 s) = 20 kHz +-1", abs(f1 - 20000) <= 1, f"{f1}")
    h = 1e-6
    d0 = (sweep_phase(h, 10.0) - sweep_phase(0, 10.0)) / h / (2 * np.pi)
    d1 = (sweep_phase(10.0, 10.0) - sweep_phase(10.0 - h, 10.0)) / h / (2 * np.pi)
    check("G1 phase derivative matches f(t)", abs(d0 - 20) < 0.01 and abs(d1 - 20000) < 1, f"{d0:.4f} {d1:.2f}")
    s = log_sweep(10, 48000)
    check("G1 starts at 0, peak -12 dBFS, no fade", s[0] == 0 and abs(_db(np.max(np.abs(s))) + 12) < 0.01 and len(s) == 480000)
    # G7
    ramp = g7_ramp(48000)
    check("G7 ramp -1 .. +1", ramp[0] == -1.0 and ramp[-1] == 1.0 and len(ramp) == 48000)
    check("G7 DC 0.5 for 2 s", np.all(g7_dc(48000) == 0.5) and len(g7_dc(48000)) == 96000)
    ck = g7_click(48000)
    check("G7 click", ck[0] == 1.0 and not ck[1:].any() and len(ck) == 48000)
    # G3, G6
    im = impulse(1, 48000)
    check("G3 impulse", im[0] == 1.0 and not im[1:].any())
    b = bursts(48000)
    check("G6 27 bursts 1 s each", len(b) == 27 * 48000)
    last = b[26 * 48000 + 24000:]; first = b[24000:48000]
    check("G6 first -60 / last +18 dBFS peak", abs(_db(np.max(np.abs(first))) + 60) < 0.01 and abs(_db(np.max(np.abs(last))) - 18) < 0.01)
    b24 = bursts(48000, 24)
    last24 = b24[28 * 48000 + 24000:]
    check("G6 up to +24: 29 bursts, last +24 dBFS peak, first 27 = default G6", len(b24) == 29 * 48000
          and abs(_db(np.max(np.abs(last24))) - 24) < 0.01 and np.array_equal(b24[:27 * 48000], b))
    # G2
    s2 = sine(1000, -6, 1, 48000)
    check("G2 sine level", abs(_db(np.max(np.abs(s2))) + 6) < 0.001)
    sys.exit(1 if fails else 0)

if __name__ == "__main__":
    _selfcheck()
