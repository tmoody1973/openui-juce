# 024: Show where the sound goes, on screen, written by the app

**Decision.** Sixteen shows the rack's routing (which device each effect hears) in words and in a map, both written by
the app from the engine's real wiring: a "Follows Bass synth" line on every effect, and the Signal path panel and
Master card from the approved rack mockup. The model also learns to name an effect's source ("for the drums" sets the
effect's input to Pads). A "Change" key on each device pre-fills the request field. Effect readouts show real units.

**Why this came up.** On December 19, 2026, request 6 ran live: an EQ and a compressor joined the rack under the bass
synth. Tarik asked whether they processed the pads. They did not: each effect takes the device directly above it
unless told otherwise, so the effects processed the synth only, and nothing on screen said so. Asking for "reverb on
the drums" would have put the reverb at the bottom, where it would process the synth chain instead. The rule was
correct but invisible. A review of the approved mockup (`docs/mockups/light/4-rack.png`) then found its Signal path
panel, Master card, empty-slot row and "Follows the bass synth" line were in no build plan.

**Options.**
1. **Show the routing now (Task 12 and a new Task 12b), before request 9 is recorded.** Cost: about one extra task
   before the milestone's final checks.
2. **Only the "Follows" line now; the Signal path panel waits for the patch view in part 3.** Cost: faster, but request
   9 is recorded without the map, and the mockup stays only partly built until then.
3. **Leave layout to the polish pass.** Cost: users keep guessing where sound goes; "reverb on the drums" goes wrong.

**What we chose and why.** Option 1, plus the pre-fill Change key. Tarik's call, on Claude's recommendation. Research
found no controlled study of chain layouts, but the conventions agree: screen order should match sound order, and
routing must be visible because beginners do not know signal flow. A close product (a plugin where you type a sound)
shows a numbered "path a sound takes" and fixed arrows between effect slots, and its buttons pre-fill the chat rather
than act directly. The panel, card and line are already in the approved mockup. The words come from the engine, not
the model, so the screen cannot disagree with the sound.

**What we gave up.** Time before the milestone's final checks. More of the Sixteen window is app-drawn rather than
generated, which is less of a showcase for the renderer (the rack itself stays generated). One effect on two
instruments still has to wait for level 3 (cables), and the model must say so. Device folding and hover tips in sound
terms wait for the polish pass.

**How we'll know if this was right.** "Add reverb to the drums" works live: the reverb's header reads "Follows" the
pads, the Signal path panel shows Pads into the reverb, and turning the reverb's mix changes the pads and not the
synth. A person can say which sound each effect changes without asking.

**What actually happened.**

