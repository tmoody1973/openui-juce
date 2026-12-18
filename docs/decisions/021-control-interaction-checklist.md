# 021: Borrow an outside kit's interaction rules as a checklist, not its code or look

**Decision.** Sixteen's controls are checked against a short list of interaction rules adapted from an
outside instrument-panel kit (Script Wizards' "instrument kit", scriptwizards.org/kit). Nothing of its code,
styling, fonts or art is used.

**Why this came up.** On December 18, 2026, Tarik found a web kit for hardware-style instrument panels with a
written guide for coding agents. Sixteen's knobs, keys and pads were being built that day. The guide states
concrete, testable behaviour (keyboard control, cancelled drags, room for the longest value) that our plan did
not cover. Getting it wrong would mean controls that work with a mouse but not a keyboard, or that jump when a
value changes, in a renderer judged partly on the quality of its code.

**Options.**
1. Use its interaction rules as a checklist for Sixteen's controls. Cost: a review pass and some small fixes.
2. Ignore it. Cost: the gaps it names stay unchecked.
3. Restyle Sixteen or its dark theme after it. Cost: new mockups and approval days before the deadline, and
   licence risk: parts of the site are CC BY-NC 4.0 (non-commercial), which does not fit an AGPLv3 project.
   It is also web code, and Sixteen has no web view.

**What we chose and why.** Option 1, Tarik's call (December 18, 2026, on Claude's recommendation). It adds
checks we lacked at almost no cost, and keeps Sixteen's approved look (decision 008) untouched.

**What we gave up.** Its ready-made controls and polish. Some rules (feedback sounds, motion timings) do not
apply to a native JUCE app and are left out.

**The checklist** (in our own words; checked at Milestone 7 part 2a Task 13, gaps become fixes):

1. Every control is reachable with Tab. Space and Enter press keys and switches. Arrow keys change knob values.
   Escape closes anything that opens (a sidebar, a pop-up).
2. A drag that is cancelled leaves the value where it started.
3. A value readout reserves room for its longest value, including unit and sign. Nothing moves when a value
   changes.
4. Pads: velocity comes from where the pad is hit (CLAUDE.md 4.2); a pad played from the keyboard uses one
   fixed velocity.
5. A disabled control looks disabled and refuses input visibly.
6. Repeated presses are safe: pressing a button twice does not double an action that should happen once.
7. Each panel is checked at its longest result, its empty state and its error state.
8. When macOS asks for reduced motion, decorative movement is skipped (only if JUCE exposes the setting; say so
   if it does not).

**How we'll know if this was right.** At Task 13, each of the eight items has a test or a recorded manual check,
and the number of gaps found is written here.

**What actually happened.**
