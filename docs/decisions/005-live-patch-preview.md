# 005: Show an edit while it streams, clean up only when it ends

**Decision.** When a follow-up reply edits the panel, each changed statement appears as it arrives. Statements that nothing uses any more are removed only once the reply has finished.

**Why this came up.** After the first request, every reply from the model is a patch: only the statements that changed. The OpenUI spec says the host merges a patch "once the patch has finished streaming", because merging early would delete statements that a half-written `root` doesn't reach yet. Seven of Sixteen's nine demo requests are edits. If edits only appear at the end, the judges see a pause and then a jump, and "streaming quality" is one of the three scores.

**Options.**
1. **Live preview, clean up at the end (chosen).** While the patch streams, the panel shows the current program with the patch's statements swapped in by name. Nothing is removed until the end, when the normal merge runs once. Cost: a slightly bigger runtime (start, push and end calls with a temporary program in between).
2. **Merge once at the end.** The simplest, and the spec's text exactly. Cost: edits show nothing until the reply ends.

**What we chose and why.** Option 1. Claude recommended it and Tarik chose it on December 11, 2026. It keeps what the spec protects (nothing is deleted early) while the panel visibly responds as tokens arrive.

**What we gave up.** During streaming, a statement the patch will delete (`name = null`) stays on screen until the reply ends. There is also a second program state to test: no conformance fixture streams a patch, so our own test has to cover it.

**How we'll know if this was right.** In Milestone 7, replay request 2 ("Add swing and a filter on every pad") at normal speed. The swing control should appear before the reply finishes, and no pad should lose its sound or settings at the end.

**What actually happened.**
