"""32-bit float WAV read/write, stdlib + NumPy. (`wave` cannot do float.)"""
import struct
import numpy as np


def write_wav(path, data, sample_rate):
    """data: float32 array shaped (frames, channels)."""
    data = np.asarray(data, dtype="<f4")
    if data.ndim == 1:
        data = data[:, None]
    frames, ch = data.shape
    payload = data.tobytes()
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(payload)) + b"WAVE")
        f.write(b"fmt " + struct.pack("<IHHIIHH", 16, 3, ch, int(sample_rate), int(sample_rate) * ch * 4, ch * 4, 32))
        f.write(b"data" + struct.pack("<I", len(payload)) + payload)


def read_wav(path):
    """Returns (float32 array (frames, channels), sample_rate). Format 3 (float) or 0xFFFE with 32 bits."""
    raw = open(path, "rb").read()
    if raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise ValueError("not a WAV file: " + str(path))
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(raw):
        tag, size = raw[pos:pos + 4], struct.unpack("<I", raw[pos + 4:pos + 8])[0]
        body = raw[pos + 8:pos + 8 + size]
        if tag == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif tag == b"data":
            data = body
        pos += 8 + size + (size & 1)
    if fmt is None or data is None or fmt[5] != 32 or fmt[0] not in (3, 0xFFFE):
        raise ValueError("expected 32-bit float WAV: " + str(path))
    return np.frombuffer(data, dtype="<f4").reshape(-1, fmt[1]).copy(), fmt[2]
