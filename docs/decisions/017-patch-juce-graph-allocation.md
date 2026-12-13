# 017: Carry a one-line patch to JUCE so the audio graph never grabs memory while playing

**Decision.** Sixteen builds JUCE 9.0.7 with one patched line in `AudioProcessorGraph`, the JUCE class that
wires pads, synths and effects together. The patch lives in `patches/juce/` and is applied to a copy of JUCE
inside the build folder; the shared JUCE download is never changed.

**Why this came up.** The audio thread, the part of the plugin that has to deliver sound on a strict deadline
many times a second, must never ask the operating system for memory: that request can stall long enough to
cause an audible click. The signed-off DSP spec forbids it outright (`docs/dsp-spec.md` section 6: zero
allocations, checked by a counter). In Task 12 of Milestone 6 the builder measured that JUCE's graph breaks
this rule. On every audio block it resizes an internal buffer without asking to reuse the memory it already
has (`juce_AudioProcessorGraph.cpp:558`, which calls `AudioBuffer::setSize` with its "avoid reallocating" flag
left off, `juce_AudioSampleBuffer.h:381`). So it grabs fresh memory whenever the block size changes, and on
the first block after every rewiring (adding, removing or restoring a device). Milestone 7 rewires on every
request a person types, so this would happen constantly.

**Options.**
1. **Patch JUCE (chosen).** Turn the "avoid reallocating" flag on in that one call. The graph already reserves
   enough memory when it is prepared (`juce_AudioProcessorGraph.cpp:807–812`), so with the flag on it never
   needs more, unless a host sends more audio channels than the graph reserved; Sixteen's engine never passes
   the graph more than two (`dsp_core/engine/Engine.cpp:178`), so that case cannot arise here. Cost: the build has to copy JUCE and apply the patch, every JUCE upgrade must re-apply it, and
   the build fails loudly if it no longer applies.
2. **Feed the graph fixed 32-sample blocks.** Our engine hands the graph exactly 32 samples at a time through
   a small queue, so block size never changes. Cost: 0.67 ms of extra delay at 48 kHz, new queue code, and it
   does nothing about the allocation after each rewiring, so the spec rule would still have to be loosened.
3. **Record an exception.** No code. Cost: the spec's zero-allocation check is loosened, and hosts that vary
   their block size risk a click at each change and at each rewiring.

**What we chose and why.** Option 1. Proposed by Claude; Tarik chose it on December 13, 2026, after first
choosing option 2 on an incomplete description. Claude's first question named only the block-size case; the
task reviewer then found the rewiring case, which option 2 cannot fix. Option 1 is the only one that meets
the spec as signed, and it adds no delay.

**What we gave up.** A stock JUCE. Anyone building the project runs a patched copy, and a JUCE upgrade now
has one more step. The patch is small enough to offer to the JUCE maintainers, which would remove the cost.

**How we'll know if this was right.** The allocation counter reads zero on the audio thread over varying
block sizes, a device being added, and a saved state being restored; a clean configure from an empty build
folder applies the patch; and the first JUCE upgrade either re-applies it in one step or no longer needs it.

**What actually happened.**

**In my words.**
