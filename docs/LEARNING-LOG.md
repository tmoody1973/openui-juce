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

