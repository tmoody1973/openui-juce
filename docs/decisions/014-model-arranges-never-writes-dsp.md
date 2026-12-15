# 014: In the entry, the model arranges tested parts and never writes sound code; add a play strip and per-device colours

**Decision.** For the buildathon entry, the model writes only OpenUI Lang (the panel) and tool calls. It never
writes audio code. Sound range grows by combining tested parts (the example-instruments engine groups A to F
and the device rack), not by generating new code. Two look additions close part of the gap with tools that
generate a fresh interface every time: a fixed play strip above every panel, and a colour per device kind.

**Why this came up.** On December 13, 2026, Claude researched VibePlugin (github.com/k1ln/VibePlugin, AGPLv3),
an audio plugin where Claude writes the sound engine itself (AssemblyScript compiled to WebAssembly, a sandboxed
code format) and an HTML interface shown in a web view. Tarik asked whether we should do the same, since it can
make any sound, and how we answer its more custom-looking panels. At stake: the entry closes December 20, and
model-written sound code would bypass the signed-off DSP spec and its tests.

**Options.**
1. **Let the model write sound code, as VibePlugin does.** Cost: no spec or tests behind what plays (CLAUDE.md
   2.3), unknown code on the audio thread (2.4), a parameter list that has to be renamed after the fact, a
   sandbox to build, and none of it is scored in the Renderer track.
2. **Arrange tested parts only, with no change to the look.** Cost: generated panels look more alike than
   VibePlugin's, because they are built from our standard components.
3. **Arrange tested parts only, and add two look features (chosen).** Cost: two small additions, one to
   Milestone 5 theming and one to Milestone 7's Sixteen window.

**What we chose and why.** Option 3. Proposed by Claude; Tarik agreed on December 13, 2026. The arrangement
approach is what the Renderer track scores (spec coverage, streaming quality, code): short OpenUI Lang streams
in line by line and renders while it arrives, a bad reply can only give a poor layout, never broken audio, and
parameters stay fixed at load so host automation and saved projects always point at the right control.

The two additions:
1. **Play strip (Milestone 7).** Sixteen shows an oscilloscope, a spectrum and an on-screen keyboard above
   every generated panel, so every request is playable and visibly alive at once. Built from the Scope,
   Spectrum and Keyboard components already in CLAUDE.md 4.2. Seen in VibePlugin's gallery player.
2. **Colour per device kind (Milestone 5).** The theme carries one named colour for each device kind (drum
   pads, synth, effect, master) in both light and dark, so a device's header and accents tell its kind at a
   glance. Uses the theme tokens Milestone 5 introduces; no imitation of any hardware (CLAUDE.md 2.6).

Also taken from the review, already within scope: knobs show their value and unit under the label, read
from the bound parameter (CLAUDE.md 4.2: range, unit and skew come from the parameter).

**This does not close the door on model-written sound after submission.** Decision 013 keeps that open:
Tarik chose Csound as one module kind in a later modular product, fenced by a limiter. That decision stands.

**What we gave up.** Sounds outside our engine are out of reach in the entry. Panels stay recognisably built
from one kit. Unmeasured claims in this entry: that short OpenUI Lang replies are faster and cheaper than
VibePlugin's code-plus-HTML replies.

**How we'll know if this was right.** All nine Sixteen requests (CLAUDE.md 4.4) work live with no audio fault
caused by a model reply; the play strip shows signal within one display frame of a note; and a reviewer can
name each device's kind from its colour without reading its header.

**What actually happened.**
