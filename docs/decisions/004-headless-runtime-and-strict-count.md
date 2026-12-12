# 004: Count the click-and-typing checks, and build the runtime that passes them outside the UI

**Decision.** A conformance case counts as passed only when every check in its folder passes, including the scripted clicks and typing. The code that runs those clicks lives in the language core (`lang/`), with no user interface, so Sixteen's controls reuse it.

**Why this came up.** The OpenUI conformance suite has 59 cases. Every case has a program check: read the text, produce the tree. Twelve cases also have a replay check: click this button, type into that field, then check what the host received. The suite's README lets a client claim either level. Two other entries claim 59 of 59. Passing the replay checks needs a runtime, the part that holds state, runs actions and calls tools. If we counted only program checks, "59 of 59" would quietly skip 12 checks a judge can see in the folders. If we built the runtime inside the test runner, Milestone 3 would have to build it a second time for the real controls.

**Options.**
1. **Strict count, runtime in `lang/` (chosen).** A case passes only when both levels pass. The runtime is a reusable part of the module, and the test runner pretends to be three tiny controls (a form, a text field, a button). Cost: more work in Milestone 2.
2. **Program checks only, replays reported separately.** Fastest to the number. Cost: the headline number hides 12 unfinished checks.
3. **Strict count, runtime inside the test runner.** Passes the checks quickly. Cost: the passing code is not the product, so the 12 passes prove nothing about Sixteen, and Milestone 3 writes it again.

**What we chose and why.** Option 1. Claude recommended it and Tarik approved ("your pick", December 11, 2026). It is the only claim that means what it says, and the OpenUI reference does the same: its runtime sits in `lang-core`, and its React package only adds controls on top.

**What we gave up.** Milestone 2 takes longer. The runtime also has to handle tools that answer later, not right away, even though every test tool answers at once, because Sixteen's tools will not.

**How we'll know if this was right.** In Milestone 3, the JUCE Form, Input and Button controls call the same runtime functions the test runner calls, with no second copy of the action or state logic. A search for the action-running code finds it in one place.

**What actually happened.**
