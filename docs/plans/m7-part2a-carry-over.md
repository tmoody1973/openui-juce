# Milestone 7 part 2a: what carries forward

Part 2a (requests 2 to 9, live and in replay; the Device component and rack level 2; the preview player) finished
on December 19, 2026 at commit e40fad7 on `milestone-7`. The final whole-branch review said "ready to merge with
fixes"; the fix wave (Amendment 16, restore keeps the rack, cards move with Up/Down, 0 warnings) passed its
re-review. Tarik replayed all 13 recordings, 01 to 09e, and confirmed each one. The items below were found and left
on purpose. Each says where it goes. Part 1's list, `docs/plans/m7-part1-carry-over.md`, still stands; this list
adds to it.

## Before the demo video (install and quality plan, `docs/plans/2026-12-19-install-and-quality-plan.md`)

These are visible on screen or in the video. All must land before December 20.

- **Position numbers skip after a spoken remove** (final review minor; fix-wave item 4, parked). After "Remove Bass
  2" the numbers read 1, 2, 3, 4, 6. Closing the gap on every "off" breaks the rule that a device switched off and
  on keeps its place (`RequestTests.cpp:1800`, `SixteenProcessor.cpp:403`), which panel rebuilds rely on. Fix: close
  the gap only when a reply's merge drops the Device statement; the controller tells the processor. Work in
  progress: `.superpowers/sdd/2026-12-18-m7-part2a-plan/item4-wip.patch` (test plus a shared `closeGap`).
- **Two bypass switches on the delay** in recordings 06 and 08 (header plus Out card). Re-record (real replies only,
  Tarik picks) or accept it.
- **LineChart clips its first and last x labels** ("2…"). A renderer defect, and the renderer is what is judged. The
  fix changes snapshots, so it needs Tarik's OK.
- **LoudnessMeter "TP" shows the live true peak** (−114.9 at silence) beside the card's session maximum. Confusing
  on the request 7 screen.
- **Check the request 7 recording** for "Integrated null LUFS" and numeric LineChart labels.
- **Signal-path rows wrap** in a narrow column (a dangling arrow, "Master" alone on a line).
- **A pad keeps its kit name** after `load_sample` replaces its sample. Read the name from `padSampleRef`.
- **Glance at WindowTips** (it now shows every editor tooltip) and at prefill overwriting a half-typed request.
- **Live finding, now fixed by Amendment 16:** an Auto effect no longer silences an effect that names its input.
  Re-check "Add reverb to the drums" then "Remove the synth" live once before recording.

## Code quality (same plan, step 2, item 11)

- `RequestTests.cpp` is 2,823 lines: split by request group. `SixteenProcessor.cpp` is 801: move the rack block
  (about lines 335 to 801) to `SixteenRack.cpp`. `Engine.cpp` is now 755 after `RackRouting.cpp` took the routing.
- `Panel::flushForTesting()` is now called by the editor on a host restore. Its contract allows hosts, but the name
  reads test-only: rename it (for example `flushNow`) with its callers.
- `restoringPanel` is set and cleared by hand in `SixteenEditor::timerCallback`: use `juce::ScopedValueSetter`.

## README and prompt (Milestone 9)

- Card order now always follows rack positions, whatever order the model wrote `root` in. Say so in the README's
  rack section and in the prompt, so a reader is not surprised.
- The README explains Auto effect inputs in one line: named inputs win; an Auto effect whose source is taken joins
  the end of that chain (Amendment 16).

## Milestone 8 (hosts, CI)

- **A rewiring waits while the host is not calling `processBlock`** (suspended or idle instrument): the master dip
  never reads silent, so the 5 ms settle timer keeps polling. Harmless once audio resumes. Check in the host tests.
- **`Engine::stopAudition` takes `loadLock` on the message thread**: a stop during a decode blocks the UI for that
  decode. Post the unload to the loader.
- **Two saves can follow one reply** when the card-order check runs before the reconcile pass; it settles in one more
  tick and nothing is rebuilt.
- **`rackOrderPatch` patches the first `root =` line**; merged programs hold one `root`, so this is theoretical.
- **`dsp_alloc` should exit 77 (skip) under ASan**, whose malloc replacement hides allocations from its counter.
- **Wall-clock tests in CI:** `lang_tests` 2,000-push bound, `render_tests` Table `tenThousandRows` (500 ms) and the
  Markdown "scales linearly" cases fail under heavy load (seen at load average 14 to 87). Re-run at low load; any
  change to a bound is Tarik's call.
- **C1 click measurements for add, remove and move** are still unmeasured; the Drive latency dip question; calling
  `setLatencySamples` after the writers lock is released.

## After submission

- The 73 per-task minor items in the ledger that the final review sorted as safe to carry: PadGrid registry and key
  layout details, Knob fixed size, CardTitle tracking, refusal detection by string, loop flag from the file name,
  re-added effects keeping old knob values, the hard-coded effect type list, MasterCard duplicating Knob paint,
  `preferredHeight` not cached, slot row mouse-only with no accessibility title, ReplyWords measuring with one text
  method and painting with another, `//` lines shown as words, and the footer using the Panel's look. The full list
  is the ledger's "minor (deferred)" lines.
- Wrapping the pads in a Device with a header (CLAUDE.md 4.3 says every device panel has one; no recording does it).
  A product call for Tarik.
- MIDI CC64, CC123 and pitch bend; the limiter crossfade; the under-5 ms pad region (owner notes in the entry
  criteria).
- Rack level 3 (free patching, splitting one source into two chains) is part 3.
