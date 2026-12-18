"""RealtimeSanitizer gate (spec 6; Task 13 controller ruling).

Runs dsp_tests and the G10 engine render (every device active) from an RTSan build with NO suppressions, then
checks every unique report: the only allowed site is the AudioProcessorGraph node callback lock
(juce_AudioProcessorGraph.cpp:922 lock / :924 unlock, ProcessOp::processWithBuffer), reached only through
juce::CriticalSection and GenericScopedLock frames. Anything else is a violation. Exit 0 PASS, 1 FAIL.

    python tests/rt/rtsan_gate.py <dsp_tests> <dsp_render>      (both from a -fsanitize=realtime build)
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "dsp"))

import lib.measure  # noqa: E402,F401  (load order: cross_measure imports from it)
from lib.cross_measure import _engine_scenario, _g10  # noqa: E402
from lib.wavio import write_wav  # noqa: E402

OPTIONS = "halt_on_error=false:print_stats_on_exit=true"
ALLOWED_CALLS = {"pthread_mutex_lock", "pthread_mutex_unlock"}
LOCK_FILES = ("juce_SharedCode_posix.h", "juce_ScopedLock.h")
GRAPH_SITES = ("juce_AudioProcessorGraph.cpp:922", "juce_AudioProcessorGraph.cpp:924")
FRAME = re.compile(r"^\s*#(\d+) 0x[0-9a-f]+ in (.*)$")


def reports(text):
    """Each report: (intercepted call, [frame text, ...]) from '==PID==ERROR: RealtimeSanitizer' to SUMMARY."""
    out, cur = [], None
    for line in text.splitlines():
        if "ERROR: RealtimeSanitizer" in line:
            cur = {"call": None, "frames": []}
        elif cur is not None and line.startswith("Intercepted call to real-time unsafe function"):
            m = re.search(r"`([^`]+)`", line)
            cur["call"] = m.group(1) if m else None
        elif cur is not None and FRAME.match(line):
            cur["frames"].append(FRAME.match(line).group(2))
        elif cur is not None and line.startswith("SUMMARY: RealtimeSanitizer"):
            out.append(cur)
            cur = None
    return out


def allowed(rep):
    """True if the report is the graph node callback lock and nothing else."""
    if rep["call"] not in ALLOWED_CALLS:
        return False
    for frame in rep["frames"][1:]:   # frame 0 is the intercepted libc call
        if any(site in frame for site in GRAPH_SITES):
            return "ProcessOp::processWithBuffer" in frame
        if not any(f in frame for f in LOCK_FILES):
            return False
    return False


def check(name, text, code):
    reps = reports(text)
    stats = re.findall(r"(Total error count|Unique error count): (\d+)", text)
    bad = [r for r in reps if not allowed(r)]
    print(f"{name}: exit {code}, reports {len(reps)}, {', '.join(f'{k} {v}' for k, v in stats)}, violations {len(bad)}")
    for r in bad:
        print(f"  VIOLATION {r['call']}:\n    " + "\n    ".join(r["frames"][:12]))
    return code == 0 and not bad and bool(stats)


def run(cmd):
    env = dict(os.environ, RTSAN_OPTIONS=OPTIONS)
    r = subprocess.run(cmd, capture_output=True, text=True, env=env)
    return r.stdout + r.stderr, r.returncode


def main():
    tests, render = (Path(a).resolve() for a in sys.argv[1:3])
    ok = check("dsp_tests", *run([str(tests)]))

    with tempfile.TemporaryDirectory() as d:
        audio, midi, n = _g10(48000)
        write_wav(f"{d}/in.wav", audio, 48000)
        s = _engine_scenario(48000, n, midi, [512])
        s.update(input=f"{d}/in.wav", output=f"{d}/out.wav", report=f"{d}/report.json")
        Path(f"{d}/g10.json").write_text(json.dumps(s))
        ok &= check("G10 render", *run([str(render), f"{d}/g10.json"]))

    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
