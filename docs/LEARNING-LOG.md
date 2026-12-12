# Learning log

A running retro. Each entry says what we expected, what happened, and what we now believe.
Claude drafts the facts; the "In my words" line is Tarik's.

---

## 2026-12-12: Milestone 2, the language runtime

**What we expected.** Milestone 2 would be "make the remaining fixtures pass": add the evaluator
features, the state store, actions, tool calls and editing, and the count would climb from 34 of 59
to 59 of 59. The 59 conformance fixtures (the official test cases every OpenUI renderer is
measured against) looked like the whole definition of done.

**What happened.**

- The program count did reach 59 of 59, by Task 7 of 15. More than half the milestone came after
  that point, and most of the real defects were found there.
- Twelve fixtures also carry a script of clicks, typing and tool answers. We chose a strict count
  (decision 004): a fixture counts only if its program *and* its script both pass. That meant
  building a headless runtime, a version of the live engine with no screen attached, that the
  renderer in Milestone 3 will reuse. The replay result is 12 of 12, so the strict count is
  59 of 59.
- Reviews after every task caught things the passing count could not:
  - Clicks during a streamed reply turned back on one line too early.
  - A test meant to catch half-written lines passed no matter what, because a JUCE text
    function returns the whole string when it finds no line break.
  - Unknown functions got no hint.
  - A test for infinite numbers could not fail, because JUCE's JSON writer prints infinity
    as `null`.
- The final whole-milestone review found two problems no fixture exercises. A host that writes
  an unchanged value back on every change would hang the app. A host that closes a panel from
  inside a callback would crash it. Both are fixed and tested. A build with memory and
  undefined-behaviour checkers switched on reported no errors.
- The streaming robustness test (each program fed in one character at a time) reported
  "53 cases", which read like full coverage. It had been silently skipping the five editing
  fixtures since Milestone 1. It now streams them too, and their patches through the live-patch
  path: 58 cases, 1 skipped (a fixture with no program), 0 crashes, 0 mismatches.

**What we now believe.**

- A pass count shows the fixtures passed. It does not show that the tests checking them are
  strict. Three times a check could not fail: the half-written-line test, the infinity test,
  and its first fix, because `-1e999` contains `1e999`. Reviewers found them. What proved each
  repair was the same move: break the code on purpose and watch the test go red.
- A summary line should say what it skipped. "53 cases" without "6 skipped" hid a gap for a
  whole milestone.
- The fixtures test what a model writes. They do not test what a host developer does with the
  runtime, and that is where the crash and the hang were. Milestone 3 is the first real host,
  so its reviews should include "what does a careless host do with this API?"

**In my words:**


---

## 2026-12-12: Milestone 3, the first screen

**What we expected.** Milestone 3 would turn the Milestone 2 runtime into real on-screen controls,
and the hard part would be getting 29 components to look right. The headline test was the
"stillness" test: stream a form in one character at a time while a test types into a field, then
re-read the program 1,000 more times, and check that focus, the cursor and the typed text never
move. We expected that test to be the thing that caught the bugs.

**What happened.**

- The stillness test passed once its timing was right (2,166 steps, 0 failures), and it found no
  bug in the product. Its first failure was a bug in the test: it set a slider to 42 while the
  streamed range was still 0 to 1, so JUCE clamped the value.
- Most of the bugs came from the reviews after each task, and the plan never named them; the last came from the memory checker (next bullet). Examples:
  a Select pick reverted by a pass that ran before JUCE's change message arrived; a slider
  drop-down left stale after a non-zero mount; the Form's slot order putting Send and Reset before
  the fields in the Tab order; and the three typing bugs behind decision 009 (typed text written
  to the wrong variable, over a new variable, or over a sibling).
- Some tests passed on the old code. Three Slider tests passed with the bug still in. They only
  proved something after we deliberately broke the code (a scratch change to the line that copies a stored value into the slider) and
  watched them go red. The same happened with the stillness test: it counted as real only after
  we forced the part of the renderer that matches controls to the program (the reconciler) to rebuild every control at one pass and it reported 1,569 failures.
- Debug and release builds disagreed by about eight times on the same work. The 2 ms rule for
  re-reading a program measured 7.8 ms in Debug and 0.941, 1.018 and 0.943 ms in release (three
  runs). We judged the rule on release (Ruling 19) and recorded the Debug cost as an observation.
- A flaky test (2 of 15 runs failed) turned out to be the test, not the product. It waited a fixed
  30 ms for a message JUCE only posts later, so under load the form closed before the typing was
  held. The fix waits for a marker message instead of a clock. Before: 5 failures in 24 loaded
  runs. After: 0 in 30 sequential and 0 in 40 loaded.
- At the gate we ran the whole suite with AddressSanitizer and UndefinedBehaviorSanitizer
  switched on (AddressSanitizer is a compiler option that stops the program the moment it reads
  memory that was already freed, a "use-after-free"). It aborted in `Panel / nestedFlushIsOnePass`.
  A control's update could call `setState`, which re-worked the whole program and freed the tree of
  controls that the on-screen pass was still walking. Every normal run had missed it, including the
  test that triggers it, because the freed memory still held its old values. The same run found a
  second test (`FixtureSweepTests`) that only passed by luck of freed memory: it looped over an
  array that belonged to a temporary that had already been destroyed. It also found that turning a
  not-a-number value into text is undefined behaviour inside JUCE. After the fixes (the Panel now
  keeps its own reference to the tree for the whole pass), the sanitizer runs reported 0 problems
  in the render tests; the only failure left is a timing test that is expected to run slower under
  the sanitizer.
- A wall-clock check from Milestone 1 (2,000 pushes under 2,000 ms) failed once in seven full
  runs when the machine was busy (2,661.96 ms). It is a carried item for CI, not changed.

**What we now believe.**

- A test that goes green on the first run has not yet proved anything. Break the code on purpose
  and see it fail, or do not trust it. This is the same lesson as Milestone 2, and it came back
  three times in this milestone (a stillness test that could not fail, three Slider tests that passed on the old code, and the 23 deliberate breaks Task 10 needed to prove its tests), so it is a habit, not an incident.
- A big integration test like stillness is good at saying "nothing moved". It is poor at saying
  why something should have moved. The reviewers' question "what if the name is only half
  written?" found more than any amount of re-reading.
- A test that passes in a normal build can still be reading freed memory. A memory checker run
  belongs before a milestone is called done, not after.
- Fixed waits in UI tests are bugs waiting for a slow day. Wait for the event, with a ceiling.
- Timing numbers need the build type next to them. Without "Debug" or "release" a number is not a
  fact.

**In my words:**
