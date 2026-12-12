#!/usr/bin/env python3
"""Pack a folder of SVGs into a stored (uncompressed), reproducible zip.
Usage: make_icons_zip.py <icons-dir> <out.zip>"""
import sys, zipfile
from pathlib import Path

src, out = Path(sys.argv[1]), Path(sys.argv[2])
with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
    for f in sorted(src.glob("*.svg")):
        info = zipfile.ZipInfo(f.name, date_time=(2020, 1, 1, 0, 0, 0))
        info.external_attr = 0o644 << 16
        z.writestr(info, f.read_bytes(), compress_type=zipfile.ZIP_STORED)
print(f"{out}: {len(list(src.glob('*.svg')))} icons")
