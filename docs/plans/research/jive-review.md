# JIVE review: lessons for openui-juce

Reviewed December 13, 2026, for the M5 theme track, the M7 parameter binding and the M8 CI work.

## What JIVE is, and how it differs from us

JIVE (https://github.com/ImJimmi/JIVE, MIT licence, so we learn ideas and paste nothing) is a JUCE library where a
developer writes a GUI as XML-like markup files plus CSS-like style sheets. A "ValueTree" (JUCE's built-in
observable tree of properties) holds the markup, and an `Interpreter` turns that tree into live components. It
hot-reloads files, ships five themes, and can auto-attach widgets to plugin parameters by name.

How we differ:
- Their input is files a developer writes and saves. Ours is a language a model streams, token by token.
- They never see half a statement, a forward reference (a name used before the line defining it arrives), an
  action or a tool call. Their markup is always whole when it is read.
- Their theme is a user-authored style sheet. Ours is a fixed pair of token sets (light and dark) chosen by the
  host app.
- Their binding is widget to parameter, directly. Ours goes control, state store, bridge, parameter, with state
  variables as the middle layer, and it needs meters flowing the other way.
- Their input is trusted. Ours is model output and must never crash or assert.

Citations are `path:line` on `main` as fetched December 13, 2026. Nothing from JIVE was built or run.

## Lessons

### Theme and tokens

**1. Switching theme: swap one set of rules, bump a version number, let cached results go stale on purpose.**
Tag: M5 Track 0 (MOO-948). Verdict: **adopt** (as a test, not new design).
JIVE's `LookAndFeel::applyTheme` removes the previous theme's rules by remembered ID, adds the new ones, and every
rule add or remove bumps a counter (`jive_style_sheets/graphics/jive_LookAndFeel.cpp:72-83, 229-257`). Each
component's resolved style is cached with that counter and is re-resolved when the counter moved
(`jive_LookAndFeel.cpp:936-940`, cache struct at `jive_LookAndFeel.h:272-280`). Note that `applyTheme` itself does
not repaint; the style sheet calls `lookAndFeelChanged` and `repaint` afterwards (`jive_StyleSheet.cpp:224-233`).
What we should do: our design already says `setLookAndFeel` reaches every child via `sendLookAndFeelChange`. Add
one rule and one test: anything a component caches from the theme (Markdown `AttributedString` and `TextLayout`
results, chart `Path`s and gradients, fonts, the chart palette) must rebuild in `lookAndFeelChanged`. Test: render
a Markdown block and a chart, switch theme, assert the cached layout colours changed, not only that a repaint
happened. Changes the plan: adds one line to section 6.2 and one test. Why adopt: this is the classic way a
theme switch looks right except for one stale block.

**2. When replacing rules, remove the old ones first or they pile up.**
Tag: M5 Track 0 (MOO-948). Verdict: **consider**.
JIVE's border-width updater explicitly removes the previous rule before adding a new one, with a comment saying
stale rules otherwise accumulate and an old value keeps applying (`jive_StyleSheet.cpp:46-55`). We have no rule
list, only two token sets, so the leak cannot happen the same way. The transferable part is a test: call
`Panel::setTheme` many times (say 1,000, alternating) and assert nothing grows (listener count, registered
LookAndFeels, cached entries). Why consider: cheap, but only matters if our `setTheme` ends up allocating.

**3. Three layers of precedence: inline wins, theme never beats the author.**
Tag: M5 Track 0 (MOO-948). Verdict: **skip** the engine, **consider** the idea.
JIVE selectors carry a three-number precedence and two special kinds: an "inline" selector that always beats
everything and a "system" selector (used by themes and fallbacks) that never beats user rules
(`jive_style_sheets/graphics/jive_StyleSelector.h:22-41`). We have no selectors and should not build a CSS
engine. The idea that fits: an argument the model writes (say a Callout tone) beats the theme default, and the
theme default beats a component's hard-coded fallback. Our `themeOf()` plus per-component arguments already gives
that order; just state it in the plan so a later contributor does not hard-code a literal colour "as a
fallback". The existing grep test for colour literals already enforces the second half.

**4. Tokens are `$name` text substituted when the sheet loads; a missing token asserts in debug.**
Tag: M5 Track 0 (MOO-948). Verdict: **skip**.
`addTokensFrom` collects properties starting with `$`, and `resolveTokens` swaps them into style values; an
unknown name logs and calls `jassertfalse` (`jive_StyleSheet.cpp:235-279`). Our tokens are typed C++ members read
through `themeOf()`, so a missing token is a compile error, which is strictly better. Do not copy the
assert-on-unknown behaviour for anything reachable from model output (see "Do not copy").

**5. Inherited properties need `sendLookAndFeelChange`; non-inherited ones do not.**
Tag: M5 Track 0 (MOO-948). Verdict: **skip** (already planned).
JIVE's line-spacing is inherited and so triggers `sendLookAndFeelChange` to reach all descendants, while
border-width only touches its own component (`jive_StyleSheet.cpp:197-222`). Our theme is set once on the root
`Panel`, and our plan already uses `sendLookAndFeelChange`. Nothing to change.

**6. A high-contrast theme ships alongside the pretty ones.**
Tag: M5 Track 0 (MOO-948). Verdict: **consider**, needs Tarik's call.
JIVE's themes are `juce`, `steel`, `material`, `synthwave` and `highContrast`
(`jive_LookAndFeel.h:16-23`, files under `jive_style_sheets/graphics/themes/`). A third token set (high contrast)
would prove the token layer really is the only place colour lives, and helps accessibility. It is new scope, not
in the design. If wanted: it also needs the 3:1 chart-palette check, so it is not free. I would not add it in M5.

### Parameter binding

**7. Bind by name, but only for widget types that can hold the value.**
Tag: M7 binding (MOO-954). Verdict: **adopt**.
JIVE's auto-attach walks the item tree and tries every item, but only Slider, Button, ComboBox and Text items are
eligible (`jive_layouts/layout/interpreter/jive_Interpreter.cpp:46-63`). The name is taken from a `parameter`
property, falling back to the item's `id` (`:65-68`); a name that matches no parameter is skipped silently
(`:75-76`). What we should do: our binder should check the control kind (Slider, Knob, Switch, Select, Label) and
silently skip a variable with no matching parameter or a control that cannot bind. Already consistent with CLAUDE.md
4.2 ("nothing else is required in the generated program"); this just writes down the eligibility list.

**8. Rebind on change: re-running attach with "no parameter" is how you detach.**
Tag: M7 binding (MOO-954). Verdict: **adopt**.
When an item's `parameter` or `id` property changes in place, JIVE re-attaches; if the new name matches nothing it
detaches, because passing a null parameter clears the attachment object
(`jive_Interpreter.cpp:508-519, 81-88`; `jive_layouts/layout/gui-items/widgets/jive_Slider.cpp:166-172`). This is
exactly our R8 problem: a follow-up response can change which variable a control is bound to, or drop the binding,
while the component keeps its identity (R10). Add M7 tests: rebind `$pad3_cutoff` to `$pad4_cutoff` on the same
slider (old attachment gone, no stray gesture, value now follows pad 4); remove the binding (control keeps its
position, parameter no longer moves). Changes the plan: adds two test cases.

**9. Attach when a component is created and again after every rebuild, never once at startup.**
Tag: M7 binding (MOO-954). Verdict: **adopt**.
JIVE attaches at item creation (`jive_Interpreter.cpp:654-656`) and its own docs warn that hand-made attachments
are lost when hot-reload rebuilds items, so you must attach in an `onLoad` callback that fires after every build
(`docs/guides/04-Audio Parameters.md:65-67`). Our reconciler keeps components alive, so we avoid most of that, but
saved-state restore and a full panel replace do rebuild. Rule for the bridge: binding is applied by the reconciler
whenever a bound component is created or its bound variable changes, and re-verified after a restore. One test:
restore saved state, then move each bound control and read the parameter.

**10. Keep the state with the processor, not the editor.**
Tag: M7 binding (MOO-954). Verdict: **adopt**.
JIVE's guide says the host may destroy and recreate the editor at any time, so parameters, undo manager and the
interpreter must live as long as the processor; the attachments hold only references to parameters so a new
editor can attach again (`docs/guides/04-Audio Parameters.md:61-63`). For us: the state store, the parsed panel
source and the bridge belong to the processor side (CLAUDE.md "saved state" already says the source is saved).
The editor owns only components. Why it matters: host-to-control updates, meters and a re-opened plugin window
all break if the store dies with the editor. Check the M7 plan puts them there; I did not read an M7 plan (none
existed when I looked).

**11. Let JUCE's own attachment classes do gestures, range, skew and text.**
Tag: M7 binding (MOO-954). Verdict: **consider**.
JIVE writes none of this itself. Slider uses `juce::SliderParameterAttachment`, Button uses
`ButtonParameterAttachment`, ComboBox uses `ComboBoxParameterAttachment` (`docs/guides/04-Audio Parameters.md:31-38`;
`jive_Slider.cpp:169`; `widgets/jive_Button.cpp:137`). That is the JUCE-supported way to get begin/end gestures,
the parameter's range, skew and text, and message-thread host-to-UI updates. I am relying on my knowledge of
those classes here and did not confirm their exact behaviour; M7 must look it up with Context7 before relying on
it (CLAUDE.md 2.1). The catch for us: our control value is a state variable, and a model-run action can change
that variable with no mouse drag, so a stock attachment's drag-based gestures do not cover that path. Option:
use stock attachments for the user-drag direction and keep our own "complete gesture" call for store-driven
changes, with the store and parameter kept in step. The risk to watch is two sources of truth fighting. Decide in
the M7 brainstorm. Does not change anything planned yet.

**12. A text label can display a parameter using the parameter's own formatting.**
Tag: M7 binding (MOO-954). Verdict: **consider**.
JIVE's `Text` item shows a parameter's value using the parameter's string-from-value function
(`docs/guides/04-Audio Parameters.md:38`). For us, a `Label` bound to `$pad3_cutoff` could show "1.2 kHz" with the
unit and rounding coming from the parameter, which matches CLAUDE.md ("range, unit and skew come from the
parameter") and spares the model from formatting numbers. Cheap, small, nice demo.

**13. The editor's undo history can be handed to the attachments.**
Tag: M7 binding (MOO-954). Verdict: **consider**, check against decision 016.
JIVE passes the parameter state's `UndoManager` into every attachment so control moves become undoable
(`jive_Interpreter.cpp:76`, `jive_Slider.cpp:166`). We have a decision 016 on versions, undo and envelope
(`docs/decisions/016-versions-undo-and-envelope.md`, currently untracked). I did not read it. Before M7 wiring,
confirm whether panel undo and parameter undo are meant to be one history or two, so the bridge does not
accidentally create a second one.

**14. Notify listeners only after the whole tree is built.**
Tag: M7 binding (MOO-954). Verdict: **adopt**.
JIVE counts in-progress interpretations and calls the "build finished" callback only when the count returns to
zero, "so that they're free to go looking around" the tree (`jive_Interpreter.cpp:641-678`); it also has an
`ignoreValueTreeChanges` guard while it edits its own tree. Our streaming makes this sharper: the reconciler
should apply one parsed batch (all statements in a chunk, including forward references that just resolved), and
only then tell the bridge to bind. Otherwise a control can bind before the variable it depends on exists. Add a
test: a forward-referenced bound slider streams in one character at a time; the parameter is never set to a
default value by the half-built control.

### Reconciler (in-place updates)

**15. JIVE keeps identity for property and child changes and rebuilds only on a whole-subtree replace.**
Tag: M7 binding (MOO-954). Verdict: **adopt** (confirms our R10 design).
A property change is forwarded to typed property objects on the existing item (`jive_Slider.cpp:133-152`). A child
added or removed inserts or removes one item (`jive_Interpreter.cpp`, `valueTreeChildAdded` and
`valueTreeChildRemoved`, roughly lines 542-580). Only `valueTreeRedirected`, where a whole tree is swapped,
removes the old item and builds a new one (`:604-633`); this is exactly why their hot-reload lost attachments
(lesson 9). Our statement-name-keyed reconciler already does the better thing (keep one component per statement
name). The lesson to keep: any code path that "swaps the whole thing" is where bindings and focus are lost, so the
1,000 re-parse test should include a path where a statement is replaced wholesale with a different component kind.

### CI

**16. Test across JUCE versions including `develop`, without letting one failure cancel the rest.**
Tag: M8 CI (MOO-962). Verdict: **consider**.
Their test workflow runs macOS and Windows against JUCE 7.0.12, 8.0.15, `master` and `develop`, with `fail-fast`
off so every cell reports (`.github/workflows/test-runner.yml:23-26`). We target JUCE 9 only. One extra
non-blocking job on JUCE `develop` would warn early of API changes. Not a gate. Do not add older versions.

**17. Sanitizers, coverage and warnings-as-errors are switches on specific cells.**
Tag: M8 CI (MOO-962). Verdict: **adopt**.
Only the macOS cell passes `-DJIVE_ENABLE_COVERAGE=ON -DJIVE_ENABLE_SANITISERS=ON` (`test-runner.yml:28-31`),
coverage is uploaded from a single `master` cell (`:38-39, 142-150`), and warnings are errors on Apple and MSVC
(`cmake/jive_compiler_and_linker_options.cmake:16-22, 29-34`) with deprecation warnings exempted. CLAUDE.md
section 7 asks for ASan, UBSan, TSan and Clang RealtimeSanitizer on `processBlock`. What we should do: make each
a CMake option, enable them on one cell each (ASan with UBSan together, TSan separate, because TSan cannot be
combined with ASan), and turn warnings-to-errors on for our own targets only, not the JUCE target. I did not read
what flags their sanitiser switch sets (the option definition was not in the files I read), and they test in
Debug only (`test-runner.yml:9`). We should run the sanitizers in a build that matches how the plugin ships as
well. Changes the plan: confirms what is already written; adds "own targets only for -Werror".

**18. pluginval at strictness 10, as an ordinary test, also failing on any sanitizer report.**
Tag: M8 CI (MOO-962). Verdict: **adopt**.
Their CMake registers pluginval as a CTest test with `--strictness-level 10`
(`cmake/pluginval.cmake:43-48`) and marks the test failed if the output contains "runtime error:", which is how
UBSan prints (`:53`). On Linux it runs under `xvfb-run` (a virtual display so a plugin with a window can load
headless; `examples.yml:182`). That matches our bar (strictness 10). Use the same two tricks: it is a CTest test
(so it runs locally and in CI the same way) and the sanitizer text fails it.
Gaps for us: they validate only the VST3 and only for two of their six examples
(`examples.yml:76-87`); we need AU (`auval`, plus pluginval on the AU) and both Sixteen targets (instrument and
effect). Use pluginval's `--validate` on each built artefact.

**19. Cache the compiler and dependency downloads.**
Tag: M8 CI (MOO-962). Verdict: **adopt**.
They use sccache (a compiler cache) and a cache of fetched CMake dependencies keyed by branch with fallback keys
(`test-runner.yml:71-84, 92-94`). JUCE builds are slow, and we build on three platforms, so this pays back at
once. Cheap to add; keep the cache keys per OS and per JUCE version.

**20. A formatting check as its own job.**
Tag: M8 CI (MOO-962). Verdict: **consider**.
A separate job installs clang-format and runs a small script that fails on unformatted code
(`test-runner.yml:161-172`). We have no formatting gate planned. Cheap, quiet, but add it only if Tarik wants
one; it can become noise for a one-person project close to a deadline.

**21. UI tests that drive the built app through the operating system's accessibility API.**
Tag: M8 CI (MOO-962). Verdict: **skip** for now.
The examples workflow runs Python tests against the real built app on macOS and Windows using an accessibility
setup action (`examples.yml:187-209`, tests under `tests/e2e/tests/`). It is the closest thing to the "types
into a field while it re-parses" test, but through the real window. Our R10 test is in-process, which is faster
and enough. This route also needs JUCE accessibility support on every component we render. Revisit only if there
is time left after M8; the cost is high and this is not on the scored list.

**22. Benchmarks exist but nothing in the two workflows I read runs them.**
Tag: M8 CI (MOO-962). Verdict: **consider**.
`tests/benchmarks/` holds layout stress and text-resize benchmarks. I found no CI step that uses them in the two
workflow files I read in full. For us, a re-parse benchmark (parse plus reconcile per chunk, 1,000 times) could
be a number we publish and guard against regressing. Not required by CLAUDE.md. Optional.

## Things JIVE does that we should NOT copy

- **Asserting on bad input.** An unknown token calls `jassertfalse` in debug (`jive_StyleSheet.cpp:272-273`). Fine
  for a developer-authored file; wrong for model output. Anything reachable from a streamed response must degrade
  quietly and surface a diagnostic (R9), never assert or crash.
- **Falling back to `id` as the parameter name** (`jive_Interpreter.cpp:65-68`). A model that happens to name a
  statement `master_volume` would auto-bind. Our rule is a state variable named like the parameter; keep
  statement names out of binding.
- **Downloading "latest" pluginval at configure time** (`cmake/pluginval.cmake:14-22`). Not reproducible and it
  needs the `gh` tool logged in. Pin a pluginval version and checksum.
- **A CSS-like selector engine** with a specificity array. Far more machinery than two token sets need.
- **Wide build matrix**: six examples across five platforms including iOS and Android and two project types
  (`examples.yml:25-26`). We have three platforms and two targets.
- **A decorator chain with `dynamic_cast` to find the widget kind** (`jive_Interpreter.cpp:56-62`). Our registry
  already knows each component's kind when it makes it.
- **Debug-only test runs** (`test-runner.yml:9`). Pair Debug with at least one optimised run, because audio and
  real-time bugs often show only in release.
- **Nothing from JIVE's code or markup** goes into our repo or plans; this document describes ideas only.

## Not read

- `.github/workflows/make-release.yml` (fetched, 303 bytes, not opened) and `verify_formatting.py`.
- JIVE's markup parser, the layout engine (flex, grid, block), transitions, and the `jive_core` property classes.
- The five theme files under `jive_style_sheets/graphics/themes/`, the default-styles headers, and
  `jive_StyleSheet.cpp` past line 284 (selector application, rule files, file watching internals).
- `Text`, `ComboBox` and `Knob` attach code (I saw only the Slider and Button attach lines and the docs table),
  the BoaBass `Parameters.h` example, and the `cmake/jive_code_coverage.cmake` and sanitiser option definitions.
- `tests/e2e/` test bodies, `tests/benchmarks/` sources, `BREAKING_CHANGES.md`, and the JUCE forum thread.
- On our side: I read the M5 design theme section (6.2) and CLAUDE.md sections 4.2 and 7. I did not read decision
  016, any M7 or M8 plan (none was there), or `docs/plans/2026-12-13-m5-plan.md` (another agent is writing it).
- Claims about what JUCE's stock attachments do (lesson 11) come from my own knowledge, not from JUCE docs or
  source read this session. Verify with Context7 before M7 code depends on them.
