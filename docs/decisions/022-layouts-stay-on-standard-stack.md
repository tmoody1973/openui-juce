# 022: Sixteen's layouts stay on the standard Stack

**Decision.** Generated panels are laid out only with OpenUI's standard Stack. We fix our renderer's sizing rules so a
fixed-size control (the pad grid, a knob) keeps its width in a row, instead of adding a Grid or a Sixteen-only layout
component.

**Why this came up.** On December 18, 2026, the owner's live run of request 2 ("Add swing and a filter on every pad")
put the controls beside the pads, as the approved mockup asks, but the pads shrank to half size, a knob vanished and a
button was cut to "Ba". The cause: a row of boxes (a flexbox, where each box asks for a width and all of them shrink
when they don't fit) let the cards, which ask for the whole row, squeeze the pad grid. The owner asked whether OpenUI
needs a grid structure to lay components out properly. Getting this wrong costs either spec coverage (the judged
score) or a demo that looks broken.

**Options.**
1. **Standard Stack, with the sizing fixed in our renderer.** Fixed-size controls stop shrinking (CSS `flex: none`,
   which the mockup itself uses); cards take the space left. The model keeps writing plain OpenUI Lang that any
   OpenUI renderer understands. Cost: layouts like "452 px, then the rest" depend on our sizing rules being right.
2. **A Sixteen-only layout component** (for example `Columns`), registered through the component API like Knob.
   Easier for the model to get right. Cost: non-standard, so it adds nothing to spec coverage and other OpenUI
   renderers would drop it.
3. **A Grid component now**, ahead of the upstream proposal (thesysdev/openui pull request #1385). Cost: if OpenUI
   ships Grid with different arguments, our model output stops matching the standard.

OpenUI's current docs (checked through Context7 the same day) have no Grid and say: "For grid-like layouts, use Stack
with direction row and wrap set to true."

**What we chose and why.** Option 1. Tarik's call, on Claude's recommendation. Judges score spec coverage, and the
bug was in how our renderer shares width, not in a missing component; a Grid would have hidden it rather than fixed
it.

**What we gave up.** The model still composes every layout from general boxes, which language models do less
reliably than filling named slots in a fixed template. Some mockup layouts may need careful prompt teaching rather
than one obvious component.

**How we'll know if this was right.** Request 2's live reply, rendered after the fix, matches docs/mockups/light/2-pads.png
(pads at full size, controls in cards to the right, nothing cut off or scrolling), with no new component. Before
submission, check whether #1385 has shipped Grid; if it has, revisit.

**What actually happened.**

