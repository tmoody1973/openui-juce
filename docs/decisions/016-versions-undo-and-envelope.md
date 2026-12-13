# 016: Add versions with undo, and a draggable envelope, to Sixteen in the entry; leave new sound features for later

**Decision.** In Milestone 7, every request becomes a version you can step back to (with undo and redo), and
Sixteen gets an envelope control you drag. New sound features (more oscillators, wave banks, a second filter,
LFOs, granular) and Pro Tools support wait until after December 20.

**Why this came up.** On December 13 Tarik compared Sixteen with the feature list of another AI-built synth.
Judges score the renderer (spec coverage, streaming quality, code); Sixteen only has to be a working example.
At stake: spending the last week on sound features judges do not score, or missing the features that make
the renderer's strengths visible.

**Options.**
1. **Match the list.** Cost: each sound feature changes the DSP spec Tarik signed off on December 11 and
   lands on the Milestone 6 session mid-build; none of it is scored.
2. **Add only what shows off the renderer.** Versions and undo exercise editing and merging by statement name
   (R8) under real use; a draggable envelope proves the component API (R11) takes a plugin developer's own
   control. Cost: two Milestone 7 issues (MOO-972, MOO-973), no spec change.
3. **Add nothing.** Cost: no undo at all, which the comparison shows people expect.

**What we chose and why.** Option 2, Tarik's call (December 13, 2026), on Claude's recommendation. The
envelope binds only to attack, decay, sustain and release parameters that already exist.

**What we gave up.** Sixteen stays a smaller instrument than the one it was compared with: two oscillators per
synth, three waveforms, one filter, no modulation, no granular, no AAX. That gap is stated, not hidden.

**How we'll know if this was right.** Undo returns the exact earlier panel and sound in a test, with controls
keeping their identity; the envelope is placed by the model in at least one recorded request; Milestone 7
still finishes by December 17.

**What actually happened.**
