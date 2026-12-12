# 006: How a control keeps its identity, what "submit" means, and what to show for unbuilt components

**Decision.** Each on-screen control is found again on every re-read of the model's program by its *written position* (where it sits in the source list), not by its position after the program is worked out. A Button checks the whole form before it fires only when its action actually sends something away. A component that is in the library but not built yet shows its children in a plain column instead of nothing.

**Why this came up.** The model's reply arrives a few characters at a time, and after each piece the whole program is re-read. If the reader treated every re-read as "new controls", a person typing in a field would lose their cursor and their text each time a new piece arrived. The brief for this project promises exactly the opposite: focus, caret and typed text survive 1,000 re-reads. Three questions fell out of that, and the written spec answers none of them.

These were Claude's rulings during the build (the address rule is Ruling 9 in the milestone ledger; the other two come from the design document, sections 6.8 and 6.9). Tarik has not yet reviewed them. Terms used below: the *reference renderer* is OpenUI's own React implementation, the one this project is measured against; a *slot* is a named place inside a component that holds child components (a Card's body, a Stack's children); a *diagnostic* is a message the renderer records about something it dropped or could not do; a *primary Button* is the highest-emphasis Button style (the main call to action); `@Each` is the language's built-in repeat, which builds one child per list item.

**Options.**

*The address rule (how a control is recognised between re-reads).*
1. **Position as written in the source (chosen).** A control's address is its parent's address plus the slot name plus its index in the list *as the model wrote it*, for example `form/fields/1/input`. A control that is the whole value of a named statement (`header = Input(...)`) simply uses that name. Two unnamed siblings at the same written index get a `~i` suffix (`…/0` and `…/0~1`), and a slot that holds one component has no index segment at all. Cost: the language code (`lang/`) had to carry each list item's original index through evaluation, a small change made test-first.
2. **Position after evaluation (what the reference renderer does).** The reference keys each child by its index in the evaluated list, and keys `@Each` children with `Fragment key={i}`. Simpler, and no change to `lang/`. The cost is real: while a reply streams, a name the model has not defined yet is dropped from its list. In `Stack([header, Input(...)])` with `header` defined later, the Input sits at position 0 until `header` arrives and at position 1 afterwards, so the Input would be thrown away and rebuilt at that moment, losing the person's cursor and text.
3. **Ask the model to name every control.** Would work, but it makes every program longer and breaks as soon as the model forgets one.

*What "submit" means (when a Button must check the form first).*
1. **The reference's rule (chosen).** The rule is taken from the reference's Button (`Button/index.tsx` lines 45-62; our copy cites it at `Buttons.cpp:55`). A primary Button inside a Form checks the whole form before firing when any step in its action sends something away: a message to the assistant, a call to a library action, or a run of a mutation (a tool call that changes something). A primary Button with no action always checks. If any field fails, nothing fires and each failing field shows its message. Cost: the rule is copied from the reference's code, not from the spec.
2. **Check on every click.** Simple, but a primary button that only does a `@Set` (the language's "assign a variable" action) or `@Reset` would refuse to work while a required field was empty.
3. **Never check, leave it to the model.** Contradicts the spec line that a form submits only when every field passes.

The spec says a form "submits only when every field passes" but never says what a submit is. Option 1 is our definition of it, and we take it from the reference's behaviour rather than from the spec's silence.

*Components not built yet.*
1. **A plain column of the children (chosen).** Milestone 3 builds 29 of the 82 standard components. For the other 53 that are registered in the library, we lay out their slot children one under another, so a `Card` holding Inputs still shows its Inputs. No error is raised, because the program is valid. Cost: those components look unstyled until Milestones 4 and 5 replace the fallback one by one.
2. **Show nothing.** Cost: a form wrapped in a Card would vanish entirely, hiding the part we can already render.
3. **Show a red "not implemented" box.** Cost: reports a problem that is ours, not the model's, and would make every demo look broken.

A name that is in no library at all is already dropped earlier, with a diagnostic, by Milestone 2.

**What we chose and why.** Claude, in each case. Position as written, because the project's central promise (stillness under re-reads) is impossible otherwise and the reference renderer visibly has this flaw. The reference's submit rule, because the spec is silent and copying a working renderer's behaviour is the least surprising choice. The plain-column fallback, because it keeps already-built controls usable while the rest is unfinished.

**What we gave up.**
- We now differ from the reference in one more place. Lists built with `@Each` are still addressed by their evaluated position, as in the reference, so a re-sorted list keeps controls by position, not by item.
- Two references to the same named statement in one tree cannot both show a control (one on-screen control cannot have two parents). The first in tree order wins; the second shows nothing and logs one diagnostic.
- The `~i` suffix has a price. If the first of two unnamed siblings at one written index disappears, the second moves from `…/0~1` to `…/0` and is rebuilt, losing its cursor and text.
- The submit rule lives in one function (`buttonNeedsValidation` in `modules/openui_juce/components/Buttons.cpp`). If the reference changes it, ours silently drifts.
- Until Milestones 4 and 5, 53 of the 82 components render as a plain column.

**How we'll know if this was right.** The stillness test streams a form one character at a time while a test types into a field, then re-reads the program 1,000 more times. Focus, caret position and text must be unchanged throughout; it reports "2166 steps, 0 failures". If a later change makes an address depend on evaluated position, that test goes red. For the submit rule: the tests in `tests/render_tests/ButtonTests.cpp` (lines 231-365) click a primary Button with no action, with a plain `@Set`, and with a mutation, with a required field empty, and check which ones are blocked. For the fallback: `tests/render_tests/ReconcilerTests.cpp` (lines 355-367) mounts a made-up component, `Box`, that is in the library but has no factory, with two children, and checks the children appear stacked.

**What actually happened.**
