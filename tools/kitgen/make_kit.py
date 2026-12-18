#!/usr/bin/env python3
"""Synthesize Sixteen's factory drum kit and loops. Stdlib only, deterministic.

Run from the repo root:  python3 -I tools/kitgen/make_kit.py
Writes samples/factory/{kit,loops}/*.wav and samples/factory/manifest.json.
Format: 48 kHz, 24-bit PCM WAV (docs/dsp-spec.md allows any WAV at any rate).
"""
import json
import math
import random
import wave
from pathlib import Path

SR = 48000
BITS = 24
PEAK = 10 ** (-1 / 20)  # -1 dBFS
SEED = 16
ROOT = Path(__file__).resolve().parent.parent.parent / "samples" / "factory"
TAU = math.tau


# ---------- primitives ----------
def noise(n, rng):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def exp_env(n, tau, attack=0.0005):
    a = max(1, int(attack * SR))
    return [min(1.0, i / a) * math.exp(-i / SR / tau) for i in range(n)]


def sweep_sine(n, f0, f1, tau_f, phase=0.0):
    out, ph = [], phase
    for i in range(n):
        f = f1 + (f0 - f1) * math.exp(-i / SR / tau_f)
        ph += TAU * f / SR
        out.append(math.sin(ph))
    return out


def square(n, f):
    return [1.0 if (i * f / SR) % 1.0 < 0.5 else -1.0 for i in range(n)]


def metallic(n, freqs):
    """Cluster of detuned square waves (808-style metal)."""
    out = [0.0] * n
    for f in freqs:
        for i, v in enumerate(square(n, f)):
            out[i] += v / len(freqs)
    return out


class Biquad:
    """RBJ cookbook biquad. kind: lp, hp, bp."""

    def __init__(self, kind, f, q=0.7071):
        w = TAU * f / SR
        al = math.sin(w) / (2 * q)
        c = math.cos(w)
        if kind == "lp":
            b0, b1, b2 = (1 - c) / 2, 1 - c, (1 - c) / 2
        elif kind == "hp":
            b0, b1, b2 = (1 + c) / 2, -(1 + c), (1 + c) / 2
        else:  # bp, constant 0 dB peak gain
            b0, b1, b2 = al, 0.0, -al
        a0, a1, a2 = 1 + al, -2 * c, 1 - al
        self.k = (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)

    def run(self, x):
        b0, b1, b2, a1, a2 = self.k
        x1 = x2 = y1 = y2 = 0.0
        out = []
        for v in x:
            y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, v, y1, y
            out.append(y)
        return out


def mul(a, b):
    return [x * y for x, y in zip(a, b)]


def mix(*parts):
    n = max(len(p[0]) for p in parts)
    out = [0.0] * n
    for sig, g in parts:
        for i, v in enumerate(sig):
            out[i] += v * g
    return out


def drive(x, k):
    d = math.tanh(k)
    return [math.tanh(v * k) / d for v in x]


def note_hz(name):
    names = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
    semis = names[name[0]] + (1 if "#" in name else 0) + 12 * (int(name[-1]) + 1)
    return 440.0 * 2 ** ((semis - 69) / 12)


# ---------- finishing ----------
def finish_oneshot(x):
    """0.25 ms fade-in, 40 ms fade-out, DC removed through the fades, peak -1 dBFS."""
    n = len(x)
    fi, fo = int(0.00025 * SR), int(0.040 * SR)
    w = [1.0] * n
    for i in range(fi):
        w[i] = i / fi
    for i in range(fo):
        w[-1 - i] *= 0.5 - 0.5 * math.cos(math.pi * i / fo)
    x = [v * g for v, g in zip(x, w)]
    for _ in range(6):  # subtract DC weighted by the fades so both ends stay at zero
        m = sum(x) / n
        x = [v - m * g for v, g in zip(x, w)]
    pk = max(abs(v) for v in x)
    return [v * PEAK / pk for v in x]


# ---------- the sixteen sounds ----------
def kick_deep(r):
    n = int(0.65 * SR)
    body = mul(sweep_sine(n, 170, 46, 0.032), exp_env(n, 0.20, 0.001))
    click = mul(Biquad("lp", 3500).run(noise(n, r)), exp_env(n, 0.004))
    return drive(mix((body, 1.0), (click, 0.25)), 1.6)


def kick_punch(r):
    n = int(0.38 * SR)
    body = mul(sweep_sine(n, 240, 58, 0.016), exp_env(n, 0.09, 0.0005))
    click = mul(Biquad("hp", 1800).run(noise(n, r)), exp_env(n, 0.003))
    return drive(mix((body, 1.0), (click, 0.35)), 3.0)


def snare_body(r):
    n = int(0.38 * SR)
    tone = mul(sweep_sine(n, 260, 178, 0.02), exp_env(n, 0.075))
    tone2 = mul(sweep_sine(n, 340, 330, 0.02), exp_env(n, 0.045))
    nz = Biquad("lp", 9000).run(Biquad("hp", 1400).run(noise(n, r)))
    return drive(mix((tone, 0.7), (tone2, 0.3), (mul(nz, exp_env(n, 0.10)), 0.75)), 1.5)


def snare_crack(r):
    n = int(0.32 * SR)
    tone = mul(sweep_sine(n, 340, 215, 0.012), exp_env(n, 0.045))
    nz = Biquad("bp", 3800, 0.8).run(noise(n, r))
    snap = mul(Biquad("hp", 5000).run(noise(n, r)), exp_env(n, 0.012))
    return drive(mix((tone, 0.55), (mul(nz, exp_env(n, 0.075)), 1.0), (snap, 0.5)), 2.2)


def clap(r):
    n = int(0.42 * SR)
    env = [0.0] * n
    for k in range(4):  # four staggered flams, then a tail
        s = int(k * 0.0105 * SR)
        for i in range(n - s):
            env[s + i] += math.exp(-i / SR / 0.0032) * (0.8 if k < 3 else 0.5)
    s = int(0.031 * SR)
    for i in range(n - s):
        env[s + i] += 0.55 * math.exp(-i / SR / 0.075)
    nz = Biquad("bp", 1300, 1.3).run(noise(n, r))
    return drive(mul(nz, env), 1.8)


def rim(r):
    n = int(0.14 * SR)
    a = mul(sweep_sine(n, 1750, 1650, 0.01), exp_env(n, 0.008))
    b = mul(sweep_sine(n, 480, 450, 0.01), exp_env(n, 0.02))
    t = mul(Biquad("bp", 3200, 1.0).run(noise(n, r)), exp_env(n, 0.003))
    return drive(mix((a, 0.6), (b, 0.5), (t, 0.5)), 2.0)


HAT_FREQS = [263.0, 400.0, 421.0, 474.0, 587.0, 845.0]


def hat(r, dur, tau, hp, level_noise=0.45):
    n = int(dur * SR)
    m = metallic(n, [f * 7.0 for f in HAT_FREQS])  # pushed up into the hat band
    m = Biquad("bp", 9500, 0.9).run(Biquad("hp", hp).run(m))
    nz = Biquad("hp", hp).run(noise(n, r))
    return mul(mix((m, 1.0), (nz, level_noise)), exp_env(n, tau, 0.0004))


def hat_closed(r):
    return hat(r, 0.14, 0.017, 7000)


def hat_open(r):
    return hat(r, 0.75, 0.15, 6500)


def hat_pedal(r):
    return hat(r, 0.22, 0.04, 5000, 0.3)


def tom(r, note, tau, glide):
    n = int(0.6 * SR)
    f = note_hz(note)
    body = mul(sweep_sine(n, f * glide, f, 0.04), exp_env(n, tau, 0.001))
    over = mul(sweep_sine(n, f * 1.5 * glide, f * 1.5, 0.04), exp_env(n, tau * 0.4))
    stick = mul(Biquad("bp", 2200, 1.0).run(noise(n, r)), exp_env(n, 0.005))
    return drive(mix((body, 1.0), (over, 0.12), (stick, 0.2)), 1.4)


def tom_low(r):
    return tom(r, "G2", 0.20, 1.5)


def tom_mid(r):
    return tom(r, "D3", 0.16, 1.45)


def tom_high(r):
    return tom(r, "A3", 0.13, 1.4)


def crash(r):
    n = int(1.7 * SR)
    nz = Biquad("hp", 4200).run(noise(n, r))
    m = Biquad("hp", 5000).run(metallic(n, [f * 5.3 for f in HAT_FREQS]))
    env = [0.65 * math.exp(-i / SR / 0.55) + 0.35 * math.exp(-i / SR / 0.14) for i in range(n)]
    env = [min(1.0, i / (0.001 * SR)) * e for i, e in enumerate(env)]
    return mul(mix((nz, 0.8), (m, 0.7)), env)


def ride(r):
    n = int(1.4 * SR)
    m = Biquad("bp", 6500, 0.7).run(metallic(n, [f * 6.1 for f in HAT_FREQS]))
    bell = mix(*[(mul(sweep_sine(n, f, f, 0.1), exp_env(n, 0.45)), g)
                 for f, g in ((1150.0, 0.5), (1688.0, 0.35), (3120.0, 0.2))])
    tick = mul(Biquad("hp", 6000).run(noise(n, r)), exp_env(n, 0.006))
    return mix((mul(m, exp_env(n, 0.33)), 0.7), (bell, 0.5), (tick, 0.3))


def cowbell(r):
    n = int(0.32 * SR)
    sq = mix((square(n, 540.0), 0.5), (square(n, 800.0), 0.5))
    sq = Biquad("bp", 700, 2.2).run(sq)
    env = [0.55 * math.exp(-i / SR / 0.012) + 0.45 * math.exp(-i / SR / 0.085) for i in range(n)]
    return drive(mul(sq, env), 2.0)


def blip(r):
    n = int(0.2 * SR)
    f = note_hz("A5")
    mod = sweep_sine(n, f * 2, f * 2, 0.1)
    out, ph = [], 0.0
    for i in range(n):  # light FM for a plucky electronic blip
        ph += TAU * (f * (1 + 0.5 * math.exp(-i / SR / 0.02))) / SR
        out.append(math.sin(ph + 1.6 * math.exp(-i / SR / 0.03) * mod[i]))
    return mul(out, exp_env(n, 0.05, 0.0008))


# name, builder, key
KIT = [
    ("kick_deep", kick_deep, None), ("kick_punch", kick_punch, None),
    ("snare_body", snare_body, None), ("snare_crack", snare_crack, None),
    ("clap", clap, None), ("rim", rim, None),
    ("hat_closed", hat_closed, None), ("hat_open", hat_open, None),
    ("hat_pedal", hat_pedal, None),
    ("tom_low", tom_low, "G2"), ("tom_mid", tom_mid, "D3"), ("tom_high", tom_high, "A3"),
    ("crash", crash, None), ("ride", ride, None),
    ("cowbell", cowbell, None), ("blip", blip, "A5"),
]


# ---------- loops ----------
def resample(x, ratio):
    n = int((len(x) - 1) / ratio)
    out = []
    for i in range(n):
        p = i * ratio
        j = int(p)
        fr = p - j
        out.append(x[j] * (1 - fr) + x[j + 1] * fr)
    return out


def build_loop(sounds, bpm, hits, swing=0.5, bars=2):
    """hits: (step 0..31, sound, gain, pan -1..1[, pitch ratio]). Wraps circularly."""
    n = round(bars * 4 * 60 / bpm * SR)
    step = 60 / bpm / 4 * SR
    left, right = [0.0] * n, [0.0] * n
    for h in hits:
        s, name, g, pan = h[:4]
        snd = sounds[name] if len(h) < 5 else resample(sounds[name], h[4])
        off = (2 * swing - 1) * step if s % 2 else 0.0  # delay every odd 16th
        start = round(s * step + off)
        a = (pan + 1) * math.pi / 4
        gl, gr = g * math.cos(a), g * math.sin(a)
        for i, v in enumerate(snd):
            k = (start + i) % n
            left[k] += v * gl
            right[k] += v * gr
    mono_mean = (sum(left) + sum(right)) / (2 * n)
    left = [math.tanh(1.2 * (v - mono_mean)) for v in left]
    right = [math.tanh(1.2 * (v - mono_mean)) for v in right]
    pk = max(max(map(abs, left)), max(map(abs, right)))
    left = [v * PEAK / pk for v in left]
    right = [v * PEAK / pk for v in right]
    # remove residual DC left by the soft clip, then keep peak at -1 dBFS
    ml, mr = sum(left) / n, sum(right) / n
    left = [v - ml for v in left]
    right = [v - mr for v in right]
    pk = max(max(map(abs, left)), max(map(abs, right)))
    return [v * PEAK / pk for v in left], [v * PEAK / pk for v in right]


def loop_straight():
    h = []
    for bar in (0, 16):
        for s in (0, 10):
            h.append((bar + s, "kick_punch", 1.0, 0.0))
        h.append((bar + 6, "kick_deep", 0.6, 0.0))
        for s in (4, 12):
            h.append((bar + s, "snare_crack", 0.95, 0.0))
        for s in range(0, 16, 2):
            h.append((bar + s, "hat_closed", 0.55 if s % 4 else 0.7, 0.25))
    h += [(0, "crash", 0.5, -0.2), (14, "hat_open", 0.55, 0.25), (28, "tom_high", 0.8, -0.35),
          (30, "tom_mid", 0.8, 0.0), (31, "tom_low", 0.9, 0.3), (20, "clap", 0.6, 0.0),
          (28 + 0, "snare_crack", 0.7, 0.0)]
    return h


def loop_swung():
    h = []
    for bar in (0, 16):
        for s in (0, 7, 10):
            h.append((bar + s, "kick_deep", 0.95 if s == 0 else 0.7, 0.0))
        for s in (4, 12):
            h.append((bar + s, "snare_body", 1.0, 0.0))
        h.append((bar + 15, "rim", 0.45, -0.3))
        for s in range(16):
            h.append((bar + s, "hat_closed", (0.7, 0.3, 0.5, 0.3)[s % 4], 0.3))
    h += [(30, "hat_open", 0.6, 0.3), (23, "rim", 0.5, -0.3), (8, "ride", 0.35, -0.4)]
    return h


def loop_perc():
    h = []
    for bar in (0, 16):
        for s in (0,):
            h.append((bar + s, "kick_deep", 0.9, 0.0))
        for s in (3, 6, 10, 13):
            h.append((bar + s, "rim", 0.5, -0.45))
        for s in (0, 3, 6, 8, 11, 14):
            h.append((bar + s, "cowbell", 0.45 if s else 0.6, 0.4))
        for s in (2, 6, 10, 14):
            h.append((bar + s, "hat_pedal", 0.6, 0.2))
        h.append((bar + 12, "clap", 0.6, 0.0))
    h += [(8, "tom_mid", 0.8, -0.2), (11, "tom_low", 0.85, 0.2), (24, "tom_high", 0.8, -0.3),
          (27, "tom_mid", 0.8, 0.0), (30, "tom_low", 0.9, 0.3)]
    # blip melody, pitched by resampling (ratios are semitone steps from A5)
    for s, st in ((1, 0), (5, 3), (9, 7), (13, 3), (17, 0), (21, 5), (25, 7), (29, 10)):
        h.append((s, "blip", 0.5, -0.1 if s < 16 else 0.1, 2 ** (st / 12)))
    return h


LOOPS = [
    ("loop_straight_120", 120, 0.5, loop_straight),
    ("loop_swung_90", 90, 0.62, loop_swung),
    ("loop_perc_128", 128, 0.5, loop_perc),
]


# ---------- io ----------
def write_wav(path, chans):
    full = (1 << (BITS - 1)) - 1
    n = len(chans[0])
    buf = bytearray()
    for i in range(n):
        for c in chans:
            v = max(-full - 1, min(full, round(c[i] * full)))
            buf += v.to_bytes(3, "little", signed=True)
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(len(chans))
        w.setsampwidth(BITS // 8)
        w.setframerate(SR)
        w.writeframes(bytes(buf))


def stats(chans):
    allv = [v for c in chans for v in c]
    pk = max(abs(v) for v in allv)
    rms = math.sqrt(sum(v * v for v in allv) / len(allv))
    return 20 * math.log10(pk), 20 * math.log10(rms)


def entry(name, rel, kind, n, ch, tempo, key, pad, bars=None):
    return {"name": name, "path": rel, "kind": kind, "seconds": round(n / SR, 6),
            "samples": n, "sample_rate": SR, "bit_depth": BITS, "channels": ch,
            "tempo": tempo, "key": key, "pad": pad, "bars": bars}


def main():
    entries, sounds = [], {}
    print(f"{'file':34s}{'peak dBFS':>10s}{'RMS dBFS':>10s}{'seconds':>9s}")
    for pad, (name, fn, key) in enumerate(KIT):
        x = finish_oneshot(fn(random.Random(SEED * 100 + pad)))
        sounds[name] = x
        rel = f"kit/{name}.wav"
        write_wav(ROOT / rel, [x])
        pk, rms = stats([x])
        print(f"{rel:34s}{pk:10.2f}{rms:10.2f}{len(x) / SR:9.3f}")
        entries.append(entry(name, rel, "one-shot", len(x), 1, None, key, pad))
    for name, bpm, swing, fn in LOOPS:
        left, right = build_loop(sounds, bpm, fn(), swing)
        rel = f"loops/{name}.wav"
        write_wav(ROOT / rel, [left, right])
        pk, rms = stats([left, right])
        print(f"{rel:34s}{pk:10.2f}{rms:10.2f}{len(left) / SR:9.3f}")
        entries.append(entry(name, rel, "loop", len(left), 2, bpm, None, None, 2))
    total = round(sum(e["samples"] for e in entries) / SR, 6)
    kit_total = round(sum(e["samples"] for e in entries if e["kind"] == "one-shot") / SR, 6)
    manifest = {"generator": "tools/kitgen/make_kit.py", "seed": SEED, "license": "CC0-1.0",
                "files": entries, "total_seconds": total, "kit_total_seconds": kit_total}
    (ROOT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"kit one-shots total: {kit_total:.3f} s; all files total: {total:.3f} s")


if __name__ == "__main__":
    main()
