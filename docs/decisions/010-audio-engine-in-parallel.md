# 010: Build the audio engine alongside the renderer, not after it

**Decision.** Work on Sixteen's audio engine (Milestone 6) starts now, in a separate working copy of the repository, while the renderer's Milestones 4 and 5 carry on in the main one.

**Why this came up.** The brief says to work through the milestones in order. That gave the audio engine one day (December 16) and the link between generated controls and sound one more (December 17). Those two milestones hold the most work in the project: about 300 audio settings, about 60 measured audio tests from the signed-off DSP spec, eight effect types, a rack of devices that can be reordered and patched, ten audio controls and fourteen tools for the model. They are also what makes this entry different from the other renderer entries. If they ran late, the working example the judges require would be incomplete. Entries close December 20.

**Options.**
1. **Run the audio engine in parallel (chosen).** The audio engine was designed with no screen code in it (`dsp_core` does not depend on the renderer), so it can be built and tested on its own while the renderer work continues. Cost: two builders run at once, so more usage. Two copies of the repo must be merged later. The "work in order" rule is loosened.
2. **Keep strict order.** Milestones 4, 5, 6 and 7, one after another. Cost: less usage and no merging, but the riskiest work gets two days at the very end, with no slack if a measured audio test fails.

**What we chose and why.** Option 1. Claude recommended it; Tarik chose it on December 12, 2026. It roughly turns two days for the audio engine into five, and it moves the riskiest unknowns (does the real-time safety checker run on this Mac, does rewiring devices stay under the 50 ms gap the spec allows) to the start instead of the end.

**What we gave up.**
- More usage while both tracks run.
- A merge step. The audio track must not change renderer files, or the two copies will collide. Milestone 7, which joins the two, still waits for Milestones 4 and 5: two of the nine demo requests need a sortable table and a chart.
- Less of one person's attention per track. Each track's reviews still run, but they run side by side.

**How we'll know if this was right.** By the end of December 15, the audio engine passes its measured DSP tests from `docs/dsp-spec.md` and makes sound from MIDI with no generated interface (Milestone 6's done-when), and Milestones 4 and 5 are on their own dates. If either track slips past its date, this decision cost more than it saved.

**What actually happened.**
