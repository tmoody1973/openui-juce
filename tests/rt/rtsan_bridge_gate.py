"""RealtimeSanitizer case for the parameter bridge (final review C1).

Runs openui_audio_tests from a -fsanitize=realtime build with NO suppressions. Its tests move parameters from a
[[clang::nonblocking]] function (automateOnAudioThread) with a bridge and bound controls alive, as a host's audio
thread delivers automation (the VST3 wrapper's processParameterChanges ends in setValueNotifyingHost). Every report
is sorted into one of two kinds:

- JUCE's own listener lock: AudioProcessorParameter::sendValueChangedMessageToListeners locks the parameter's
  juce::CriticalSection around every listener call (juce_AudioProcessorParameter.cpp:113 lock / :121 unlock), with or
  without a bridge. It is JUCE's, not the bridge's, so it is counted and shown, not failed. It is also the proof that
  the realtime region was sanitized: a run with none of these reports proves nothing and FAILS. A stack that also
  holds a ParameterBridge or openui:: frame is not JUCE's alone and is a violation (tests/rt/test_rtsan_bridge_gate.py).
- Anything else is a violation: something a parameter listener did on the audio thread (before the fix, the
  bridge's ParameterAttachment posting a message: a lock, a realloc and run-loop calls).

    python tests/rt/rtsan_bridge_gate.py <openui_audio_tests>     (from a -fsanitize=realtime build)
Exit 0 PASS, 1 FAIL.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from rtsan_gate import ALLOWED_CALLS, LOCK_FILES, reports, run  # noqa: E402

JUCE_LISTENER_SITES = ("juce_AudioProcessorParameter.cpp:113", "juce_AudioProcessorParameter.cpp:121")
# Our code anywhere in the stack: JUCE's lock reached from a bridge listener (one moving a second parameter, say) is
# ours to fix, not JUCE's (part 0 N2, decision 018).
OUR_FRAMES = ("ParameterBridge", "openui::")


def juce_listener_lock(rep):
    """True if the report is JUCE's own parameter listener lock, reached through lock frames only, with none of our
    frames anywhere in the stack."""
    if rep["call"] not in ALLOWED_CALLS:
        return False
    if any(mark in frame for frame in rep["frames"] for mark in OUR_FRAMES):
        return False
    for frame in rep["frames"][1:]:   # frame 0 is the intercepted libc call
        if any(site in frame for site in JUCE_LISTENER_SITES):
            return "AudioProcessorParameter::sendValueChangedMessageToListeners" in frame
        if not any(f in frame for f in LOCK_FILES):
            return False
    return False


def main():
    text, code = run([str(Path(sys.argv[1]).resolve())])
    reps = reports(text)
    stats = re.findall(r"(Total error count|Unique error count): (\d+)", text)
    juce_lock = [r for r in reps if juce_listener_lock(r)]
    bad = [r for r in reps if not juce_listener_lock(r)]

    print(f"openui_audio_tests: exit {code}, reports {len(reps)}, {', '.join(f'{k} {v}' for k, v in stats)}, "
          f"JUCE listener lock {len(juce_lock)}, violations {len(bad)}")
    for r in bad:
        print(f"  VIOLATION {r['call']}:\n    " + "\n    ".join(r["frames"][:12]))
    if not juce_lock:
        print("  no JUCE listener lock report: the realtime region was not sanitized, so this run proves nothing")

    ok = code == 0 and not bad and bool(juce_lock) and bool(stats)
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
