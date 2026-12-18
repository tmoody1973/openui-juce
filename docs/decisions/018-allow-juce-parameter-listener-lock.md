# 018: Allow JUCE's own parameter lock on the audio thread

**Decision.** The audio thread may take a second lock: the one JUCE takes inside every parameter change
(`listenerLock` in `AudioProcessorParameter::sendValueChangedMessageToListeners`,
`juce_AudioProcessorParameter.cpp:113`). Recorded as Amendment 14 of `docs/dsp-spec.md`.

**Why this came up.** The audio thread, the part of the plugin that must deliver sound on a strict deadline,
may not wait on a lock (a gate that lets only one thread through at a time), because a wait can cause an
audible click. Until now the spec allowed exactly one exception, a lock inside JUCE's audio graph. At the
Milestone 7 part 0 final review, a new test ran host automation (a DAW moving a knob on its own, from the audio
thread) under the RealtimeSanitizer, a compiler tool that reports every lock the audio thread takes. It found
that JUCE locks `listenerLock` on every parameter change, even when nothing is listening. Every JUCE plugin
does this; it was not caused by our code, and it was invisible before because no test automated a parameter
under the sanitizer.

**Options.**
1. **Allow it (chosen).** Amend the rule to name two locks. The test still fails on any other lock, wait or
   memory request, including one a listener takes itself. (Known gap: a listener that moves a second parameter
   from the audio thread would be counted as this lock; nothing does that today, and the gate is to be tightened
   in part 1.) Cost: the audio thread can wait briefly if a host
   automates a parameter at the moment the message thread is adding or removing a listener on it, which
   happens when the parameter bridge is created or torn down.
2. **Patch JUCE.** Replace the lock with a list that needs no lock, in the patched JUCE we already carry
   (decision 017). Cost: several hours, a second patch to re-apply on every JUCE upgrade, and risk in code that
   every host's automation passes through.

**What we chose and why.** Option 1. Proposed by Claude; Tarik chose it on December 16, 2026. The lock is
uncontended except while listeners are added or removed, and every JUCE plugin, including those built on
JUCE's own `AudioProcessorValueTreeState`, already ships with it.

**What we gave up.** The spec's "one exception" rule is now two exceptions, and a rare, short wait during bridge
setup or teardown is possible while a host automates.

**How we'll know if this was right.** The bridge RealtimeSanitizer gate (`openui_audio_rtsan_gate`) passes with
only this lock and the graph lock reported; host tests in Milestone 8 (pluginval, a DAW automating while a panel
opens and closes) show no clicks.

**What actually happened.**
