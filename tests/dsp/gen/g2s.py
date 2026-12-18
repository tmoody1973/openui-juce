"""G2S (spec Amendment 11): the G2 440 Hz sine at -6 dBFS (peak, phase 0) in the left channel, silence in the right.
Stereo float array (frames, 2). Used for Delay p5 (ping-pong) in C1. Built from `generators.sine`, unchanged.
Self-check: python g2s.py"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generators as g  # noqa: E402


def g2s(seconds, rate):
    left = g.sine(440, -6, seconds, rate)
    return np.stack([left, np.zeros_like(left)], axis=1)


def _selfcheck():
    x = g2s(1, 48000)
    checks = {
        "G2S shape": x.shape == (48000, 2),
        "G2S left is G2": np.array_equal(x[:, 0], g.sine(440, -6, 1, 48000)),
        "G2S left peak -6 dBFS": abs(20 * np.log10(np.max(np.abs(x[:, 0]))) + 6) < 0.001,
        "G2S right silent": not np.any(x[:, 1]),
    }
    for name, ok in checks.items():
        print(f"{'ok  ' if ok else 'FAIL'} {name}")
    return all(checks.values())


if __name__ == "__main__":
    sys.exit(0 if _selfcheck() else 1)
