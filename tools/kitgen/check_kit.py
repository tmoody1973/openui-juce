#!/usr/bin/env python3
"""Self-check for samples/factory. Stdlib only. Exits non-zero on any failure.

Run from the repo root:  python3 -I tools/kitgen/check_kit.py
"""
import json
import math
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent / "samples" / "factory"
fails = []


def fail(name, msg):
    fails.append(f"{name}: {msg}")
    print(f"FAIL {name}: {msg}")


def load(path):
    with wave.open(str(path), "rb") as w:
        ch, sw, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    full = float(1 << (8 * sw - 1))
    vals = [int.from_bytes(raw[i:i + sw], "little", signed=True) / full
            for i in range(0, len(raw), sw)]
    return ch, sw * 8, sr, n, [vals[c::ch] for c in range(ch)]


def main():
    m = json.loads((ROOT / "manifest.json").read_text())
    total = 0.0
    for e in m["files"]:
        name = e["name"]
        p = ROOT / e["path"]
        if not p.is_file():
            fail(name, "file missing")
            continue
        try:
            ch, bits, sr, n, chans = load(p)
        except Exception as ex:  # noqa: BLE001 - report any parse problem
            fail(name, f"does not parse: {ex}")
            continue
        total += n / sr
        for k, got in (("channels", ch), ("bit_depth", bits), ("sample_rate", sr), ("samples", n)):
            if e[k] != got:
                fail(name, f"{k} manifest {e[k]} != file {got}")
        peak = max(abs(v) for c in chans for v in c)
        pk_db = 20 * math.log10(peak) if peak else -999.0
        if not -1.5 <= pk_db <= -0.9:
            fail(name, f"peak {pk_db:.2f} dBFS outside [-1.5, -0.9]")
        dc = max(abs(sum(c) / len(c)) for c in chans)
        if dc > 1e-4:
            fail(name, f"DC mean {dc:.2e} too large")
        if e["kind"] == "one-shot":
            tail = int(0.005 * sr)
            tail_pk = max(abs(v) for c in chans for v in c[-tail:])
            if tail_pk > 0.01:
                fail(name, f"last 5 ms peak {tail_pk:.4f} not near silent")
            if n / sr > 2.0:
                fail(name, f"one-shot too long: {n / sr:.2f} s")
        else:
            want = round(e["bars"] * 4 * 60 / e["tempo"] * sr)
            if want != n or abs(e["bars"] * 4 * 60 / e["tempo"] * sr - n) > 1e-6:
                fail(name, f"length {n} != {e['bars']} bars at {e['tempo']} bpm ({want})")
        print(f"ok   {name:20s} {n / sr:7.3f} s  peak {pk_db:6.2f} dBFS  dc {dc:.1e}")
    if abs(total - m["total_seconds"]) > 1e-3:
        fail("manifest", f"total_seconds {m['total_seconds']} != measured {total:.6f}")
    print(f"total seconds of audio: {total:.3f}")
    print("CHECK FAILED: " + str(len(fails)) + " problem(s)" if fails
          else f"CHECK PASSED: {len(m['files'])} files, {total:.3f} s total")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
