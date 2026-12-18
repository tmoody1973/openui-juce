"""Self-test for rtsan_bridge_gate.juce_listener_lock (part 0 N2, decision 018).

The reports below are written by hand in RealtimeSanitizer's format; they test the parser and the sorting rule, not
any audio. JUCE's parameter listener lock is allowed; the same lock reached from a bridge frame (a listener moving a
second parameter) is a violation.

    python tests/rt/test_rtsan_bridge_gate.py        Exit 0 PASS, 1 FAIL.
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from rtsan_bridge_gate import juce_listener_lock  # noqa: E402
from rtsan_gate import reports  # noqa: E402

LOCK_TOP = """\
==4242==ERROR: RealtimeSanitizer: unsafe-library-call
Intercepted call to real-time unsafe function `pthread_mutex_lock` in real-time context!
    #0 0x000100a01000 in pthread_mutex_lock+0x20 (librtsan.dylib:arm64+0x1000)
    #1 0x000100a02000 in juce::CriticalSection::enter() const juce_SharedCode_posix.h:36
    #2 0x000100a03000 in juce::GenericScopedLock<juce::CriticalSection>::GenericScopedLock(juce::CriticalSection const&) juce_ScopedLock.h:67
    #3 0x000100a04000 in juce::AudioProcessorParameter::sendValueChangedMessageToListeners(float) juce_AudioProcessorParameter.cpp:113
    #4 0x000100a05000 in juce::AudioProcessorParameter::setValueNotifyingHost(float) juce_AudioProcessorParameter.cpp:54
"""

TEST_CALLER = """\
    #5 0x000100a06000 in (anonymous namespace)::automateOnAudioThread(juce::RangedAudioParameter&, int) BridgeTests.cpp:56
    #6 0x000100a07000 in BridgeTests::runTest() BridgeTests.cpp:300
"""

BRIDGE_CALLER = """\
    #5 0x000100a06000 in openui::audio::ParameterBridge::Bound::parameterValueChanged(int, float) ParameterBridge.cpp:58
    #6 0x000100a07000 in juce::AudioProcessorParameter::sendValueChangedMessageToListeners(float) juce_AudioProcessorParameter.cpp:117
    #7 0x000100a08000 in juce::AudioProcessorParameter::setValueNotifyingHost(float) juce_AudioProcessorParameter.cpp:54
    #8 0x000100a09000 in (anonymous namespace)::automateOnAudioThread(juce::RangedAudioParameter&, int) BridgeTests.cpp:56
"""

OPENUI_CALLER = """\
    #5 0x000100a06000 in openui::render::Panel::flush() Panel.cpp:210
    #6 0x000100a07000 in (anonymous namespace)::automateOnAudioThread(juce::RangedAudioParameter&, int) BridgeTests.cpp:56
"""

END = "SUMMARY: RealtimeSanitizer: unsafe-library-call\n"


def one(text):
    reps = reports(text)
    assert len(reps) == 1, reps
    return reps[0]


class GateSortsLockReports(unittest.TestCase):
    def test_plain_listener_lock_passes(self):
        self.assertTrue(juce_listener_lock(one(LOCK_TOP + TEST_CALLER + END)))

    def test_lock_inside_the_bridge_fails(self):
        self.assertFalse(juce_listener_lock(one(LOCK_TOP + BRIDGE_CALLER + END)))

    def test_lock_under_any_openui_frame_fails(self):
        self.assertFalse(juce_listener_lock(one(LOCK_TOP + OPENUI_CALLER + END)))

    def test_lock_taken_by_a_listener_fails(self):
        # The lock is the bridge's own, not JUCE's listener site.
        text = LOCK_TOP.split("    #3")[0] + (
            "    #3 0x000100a04000 in openui::audio::ParameterBridge::flush() ParameterBridge.cpp:290\n") + END
        self.assertFalse(juce_listener_lock(one(text)))


if __name__ == "__main__":
    result = unittest.main(exit=False, verbosity=2).result
    ok = result.wasSuccessful()
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)
