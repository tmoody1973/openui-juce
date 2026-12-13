#!/usr/bin/env python3
"""run.py <ID> --render <dsp_render> [--work <dir>]
Exit 0 PASS, 1 FAIL, 77 SKIPPED (BLOCKED measurement)."""
import argparse
import hashlib
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from lib.measure import MEASUREMENTS, Blocked, Context  # noqa: E402

# A measurement is provisional until the independent generators are reviewed (design 6.11): no SHA256SUMS, or a
# listed file that is missing or no longer matches its reviewed hash.
def provisional_label(gen_dir):
    sums = gen_dir / "SHA256SUMS"
    if not sums.exists():
        return " PROVISIONAL (generator unreviewed)"
    changed = []
    for line in sums.read_text().splitlines():
        if not line.strip():
            continue
        digest, name = line.split(maxsplit=1)
        path = gen_dir / name.lstrip("*")
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest.lower():
            changed.append(path.name)
    return f" PROVISIONAL (generator changed since review: {', '.join(changed)})" if changed else ""


PROVISIONAL = provisional_label(HERE / "gen")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("id")
    ap.add_argument("--render", required=True)
    ap.add_argument("--work")
    args = ap.parse_args()

    if args.id not in MEASUREMENTS:
        print(f"{args.id} unknown measurement", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        work = args.work or tmp
        Path(work).mkdir(parents=True, exist_ok=True)
        try:
            measured, passed, mark = MEASUREMENTS[args.id](Context(args.render, work))
        except Blocked as e:
            print(f"{args.id} BLOCKED {e}{PROVISIONAL}")
            return 77
        except Exception as e:  # a crash is a FAIL, never a silent pass
            print(f"{args.id} measured=error({e}) pass=n/a FAIL{PROVISIONAL}")
            return 1
    print(f"{args.id} measured={measured} pass={mark} {'PASS' if passed else 'FAIL'}{PROVISIONAL}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
