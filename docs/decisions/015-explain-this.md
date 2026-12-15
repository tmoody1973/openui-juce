# 015: Add "Explain this" to Sixteen, with facts from the engine and a "try it" sweep

**Decision.** Sixteen gets a tenth required request: "explain this device" (and variants such as "what does
resonance do here?"). It returns a short panel: a labelled signal-flow strip, one plain-language line per
control, and a "try it" button per control that sweeps it so you hear the change. The facts come from text we
write and check, returned by a new `describe_device` query tool; the model only lays them out. The sweep runs
through a new `sweep_control` mutation tool. Planned for Milestone 7.

**Why this came up.** On December 13, 2026, Tarik set the long-term audience for Sixteen as people curious about
electronic production who do not know the technical side or where to start (see
`docs/plans/sixteen-long-term-direction.md`). "The panel teaches" needed a real feature behind it. At stake: a
model explaining our engine from memory can be confidently wrong about how our filter or envelope behaves.

**Options.**
1. **Leave it until after submission.** Cost: the teaching idea stays a claim in the README with nothing to try.
2. **Let the model explain from its own knowledge.** Cost: no check on accuracy; explanations can contradict what
   the engine actually does.
3. **Explanations from checked engine text, laid out by the model, with a sweep to hear each control
   (chosen).** Cost: two tools, a written description per device kind, and a tenth demo request in Milestone 7.

**What we chose and why.** Option 3. Proposed by Claude, approved by Tarik on December 13, 2026. It follows
decision 014 (the model arranges, the facts and the sound come from us), and the explain panel is built from
standard components (Markdown, Steps or a row of Cards, Callout, Buttons), so it also shows the renderer
handling a text-and-layout panel, not only controls.

What gets built:
1. **`describe_device` (Query).** Returns, for one device slot: its kind, its signal path in order (for a synth:
   oscillators, filter, amp, out), and per parameter a one-line plain-language description, unit and range.
   The text is authored per device kind (drum pads, synth, each of the eight effect types, master) and reviewed
   by Tarik. Optionally one "under the hood" line per device naming the JUCE class it is built on, for developers.
2. **`sweep_control` (Mutation).** Sweeps one bound parameter from its minimum to its maximum over about two
   seconds while sound plays, then restores the exact starting value. Rules:
   - the sweep is stepped on the message thread; the audio thread only reads the parameter's atomic value, as
     for any knob (CLAUDE.md 2.4), and the parameter's own smoothing removes steps;
   - it does not open a host gesture, so the DAW does not record the sweep as automation;
   - a second request, a user touch on the control, or removing the device stops the sweep and restores the value.
3. **Demo request 10:** "Explain this device", recorded for replay like the other nine (CLAUDE.md 4.4).
4. **A collapsible teaching sidebar** (added December 13, 2026, Tarik's call). The explain panel opens in a
   sidebar down the right of Sixteen's window, a second live OpenUI panel next to the rack, opened and closed
   by a button in the status strip. The rack stays clean. The panel is laid out as short steps, not a page of
   text: one idea per step (about two sentences), something to do in every step (a "try it" button, a pad, a
   knob), a check at the end ("hear how the top got brighter?"), and visible progress. Built from Steps,
   Accordion, Callout, Markdown, Buttons and CheckBox. Sidebar controls bind to the same parameters as the
   rack, so a lesson moves the real instrument. Open question for the Milestone 7 design: whether two panels
   can share one parameter bridge, which was planned around a single state store.

A full beginner course (authored lessons, replayed from files) and a "point at the control" highlight are
after submission; see `docs/plans/sixteen-long-term-direction.md`.

**Scope from the "Explain this" requirement set (added December 13, 2026, Tarik's call).** Tarik supplied
requirements X1 to X11 ("2.2 Explain this, principle 5"). In the entry:
- **X1 Explain a device**, also from an Explain button in every device header (pads, synths, effects).
- **X2 Explain a control by asking** ("what does resonance do here?"): one or two sentences and a Try it.
- **X3 Try it**, changed: the sweep goes low to high and back over a few seconds while the instrument plays a
  short phrase (a new small capability: the engine plays a fixed note phrase during the sweep), then restores the
  exact original value. The requirement's "recorded as one undoable step" is dropped for the entry: Sixteen has
  no undo system, and the value is restored.
- **X5 Explain the rack** ("how do these fit together?"): the whole rack's signal path from `list_devices`,
  checked in a test against the engine's actual routing.
- **X10 Offline basics:** with no model provider set, Sixteen builds the explain panel itself, as OpenUI Lang
  generated by host code from the `describe_device` text, so Explain works with the network off.
- **X11 Never interrupts:** explanations appear only in the sidebar; a test checks that opening or closing an
  explanation leaves the audio unchanged.

Also in the entry (Tarik, December 13, 2026): X4 highlight (MOO-991) and X7 compare and A/B (MOO-990), the
latter built on versions and undo from decision 016.

After submission: X2's right-click menu (hosts use right-click on plugin controls for their own menus), X6
"why does it sound like that?", X8 show the code (Csound devices, decision
013), X9 plain and technical levels, and Csound devices in X1.

This adds to the brief's list of nine requests in CLAUDE.md 4.4; CLAUDE.md itself is not edited. No DSP change,
so `docs/dsp-spec.md` is untouched.

**What we gave up.** Milestone 7 grows by two tools and the per-device text. Explanations cover only what we
wrote; a question outside that text gets no engine-backed answer, and the model must say so rather than guess.

**How we'll know if this was right.** A first-time user, given only "explain this device", can say in their own
words what one control does after pressing its "try it" button. Tests check that every parameter of every device
kind has a description, and that after any sweep the parameter is back at its starting value exactly.

**What actually happened.**

**Tools, components and tests from the requirement set (added December 13, 2026).** Names follow Tarik's spec
section 2.4; `audition_control` above is renamed `sweep_control`.
- Entry tools: `describe_device(slot)`, `describe_rack()` (devices in order, connections, shared clock),
  `describe_control(variable)` (one control's record), `sweep_control(variable, seconds)`. After submission:
  `diff_since`, `highlight`, `set_ab`.
- The flow strip is a custom `SignalFlow` component registered through the component API (R11); the rest of an
  explain panel uses standard components (Stack, Card, Text, Callout, Steps, Button).
- **Try it opens no host gesture** (Tarik, December 13, 2026). The spec text asked for a begin/end gesture so a
  DAW could undo the sweep; that would write the sweep into an automation lane during recording and break the
  spec's own "recording unaffected" test. The value is restored exactly, so there is nothing to undo.
- Entry tests (spec 2.5): truthfulness (an explanation names nothing `describe_device` and `describe_rack` do not
  report); Try it (every control of every built-in device: value restored exactly, audio changes during the
  sweep); offline (X1, X2, X5 with no provider and no network); non-interference (open, use and close
  explanations during playback and recording: no dropouts, recording unaffected); renderer (explain panels
  streamed one character at a time: no crash). Highlight state surviving re-parse is tested in the entry (MOO-991). After submission: code links (Csound),
  the undo step. "F5" is requirement F5 in `mission-and-explain.md` section 2.1 (first sound): time from first launch to first sound, measured in a test, under 30 seconds on a clean machine. It belongs to "First sound" (F1 to F5), not to Explain. **First sound F1 to F5 is in the entry, Milestone 7 (Tarik, December 13, 2026).**

Source: Tarik's `mission-and-explain.md` (read in full December 13, 2026). Its Part 2 says it starts after milestones 0 to 10; Tarik's in-session call the same day puts the entry items above into Milestone 7. Its 2.3 and 2.5 ask for a host gesture and one undo step on Try it; Tarik overruled that the same day (above).
