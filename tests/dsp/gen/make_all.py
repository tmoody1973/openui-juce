"""Write every reference signal: python make_all.py <outdir> <rate>   (G8 not built: waits for EBU Tech 3341)."""
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))   # tests/dsp, for lib.wavio
sys.path.insert(0, str(Path(__file__).resolve().parent))
from lib.wavio import write_wav
import generators as g

def stereo(x):
    return np.stack([x, x], axis=1)

def build(rate):
    """name -> (float array, channels, file rate). G7 fixes its own rates; all else follows `rate`."""
    return {
        "G1_sweep.wav": (g.log_sweep(10, rate), 2, rate),
        "G3_impulse.wav": (g.impulse(1, rate), 2, rate),
        "G4_white.wav": (g.white_noise(10, rate), 2, rate),
        "G5_pink.wav": (g.pink_noise(10, rate), 2, rate),
        "G6_bursts.wav": (g.bursts(rate), 2, rate),
        "G7_dc.wav": (g.g7_dc(), 1, 48000),
        "G7_ramp.wav": (g.g7_ramp(), 1, 48000),
        "G7_click.wav": (g.g7_click(), 1, 48000),
        "G7_1k_48k.wav": (g.sine(1000, -6, 5, 48000), 1, 48000),
        "G7_1k_44k1.wav": (g.sine(1000, -6, 5, 44100), 1, 44100),
        "G7_440.wav": (g.sine(440, -6, 10, 48000), 1, 48000),
        "G9_silence.wav": (g.silence(10, rate), 2, rate),
        "G9_impulse_tail.wav": (g.impulse_tail(rate), 2, rate),
        "G10_mix.wav": (g.g10_mix(rate), 2, rate),
    }

def main(outdir, rate):
    out = Path(outdir); out.mkdir(parents=True, exist_ok=True)
    for name, (x, ch, fs) in build(rate).items():
        write_wav(out / name, stereo(x) if ch == 2 else x, fs)
        print(f"{name:22s} frames={len(x):8d} channels={ch} rate={fs}")
    (out / "G10_midi.json").write_text(json.dumps(g.g10_midi(rate), indent=1))
    print("G10_midi.json")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: make_all.py <outdir> <rate>")
    main(sys.argv[1], int(sys.argv[2]))
