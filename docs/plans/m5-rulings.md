# Milestone 5 rulings

Decisions made while carrying out the Milestone 5 plan (`docs/plans/2026-12-13-m5-plan.md`). Each entry gives what was
decided, why, and what it costs if it turns out wrong. Values marked "proposed" wait for Tarik's approval.

## Ruling 1: proposed token values (Task 0.1, MOO-948)

**Decided.** The light surfaces, inks, hardware colours, accent and meter are the light mockups' `:root` values, and the dark
surfaces and inks are the charcoal mockups' values; both are pinned by `ThemeTests`. Everything below is proposed (design 8.2
and 8.3; the high-contrast set is design 8 item 0) and lives in `modules/openui_juce/theme/Theme.cpp`:

- Light: `border` is `hairline` (#CBC5BA) and `secondaryInk` is `muted` (#5A564F), as the light mockups use them; link
  #1F4E8C, selection #3A3D42, focus #2F5D8A, primary #2C2E31, on-primary #F3EFE8.
- Light tones (accent, fill, ink): neutral #5A564F, #E8E4DC, #1D1E20; info #2F5D8A, #E3EAF2, #1F4A73; success #2F7A3A,
  #E2EFE3, #1F5A28; warning #B07A10, #F5ECD6, #6B4A08; danger #B3261E, #F6E1DE, #8E1F18; inverted #F3EFE8, #1D1E20, #F3EFE8.
- Light chart: #2F5D8A, #1F7A6E, #7A3E8E, #A8432F, #5E6B1F, #4A5560, #A33A6B, #8A6212, #4B4FA6, #2F7A3A, #7A4A2A.
- Light device kinds (pads, synth, effect, master): #4A6A8A, #6E5BA8, #2F7A6E, #1D1E20.
- Dark roles the charcoal mockups do not show: field #24272A, hint and key-muted = muted, function key #2E3236, display
  #0F1011, display ink #F3EFE8, display dim #9A958C; link and focus #8FB4F0, selection #C9CED3, primary #F3EFE8, on-primary
  #121314.
- Dark tones: neutral #9BA1A6, #24272A, #F3EFE8; info #6FA3D6, #1E2A36, #A9C8E8; success #6FC27E, #1E2E22, #A6DDB0; warning
  #D6A94A, #33291A, #E8C98A; danger #E07068, #3A1F1D, #F0A8A2; inverted #1D1E20, #F3EFE8, #1D1E20.
- Dark chart: #6FA3D6, #4FC2B0, #B98AD0, #E08A72, #A9B85A, #9AA6B2, #E07BA8, #D6A94A, #8F93E8, #6FC27E, #C4926A. Dark
  device kinds: #7FA3C8, #A897E0, #4FC2B0, #D8D4CC.
- Code colours: today's `TextBlocks.cpp` values in light and dark (plain #D4D4D4, keyword #569CD6, string #CE9178, comment
  #6A9955, number #B5CEA8, highlight #264F78), drawn on `display`, which is near black in every theme.
- High contrast in full: ground #F0F0F0, panel and field #FFFFFF, hairline and dashed outline #595959, border #3D3D3D, ink
  #000000, secondary ink #1F1F1F, muted #2E2E2E, hint #3D3D3D; key and display #000000 with white ink, key muted #D0D0D0,
  display dim #C8C8C8, function key #D9D9D9, seg off #262626; accent #C2410C, meter #00715A, link and focus #0033CC,
  selection and primary #000000, on-primary #FFFFFF. Tones: neutral #3D3D3D, #F0F0F0, #000000; info #003A8C, #E8F0FD,
  #002D6E; success #005A1E, #E6F4EA, #004717; warning #6B4100, #FFF4DB, #5A3700; danger #9E0000, #FDECEC, #8A0000; inverted
  #FFFFFF, #000000, #FFFFFF. Code on black: plain #FFFFFF, keyword #7CC4FF, string #FFB38A, comment #8FC27A, number
  #C8E6B0; code highlight #0D2740, a dark navy on which every code colour still reads at 7:1 when selected (comment, the
  lowest, 7.36:1). Chart: #1F4A73, #0F5F55, #5E2A70, #8A3220, #4A5512, #3A434C, #85284F, #6E4C00, #3A3E8C, #1F5F2A, #5E3518.
  Device kinds: #1F4A73, #5E2A70, #0F5F55, #000000.
- Series marks: light and dark draw solid lines with round dots. High contrast gives series `i` marker `i % 6` (circle,
  square, triangle, diamond, cross, plus) and dash `i % 4` (solid, 6-3, 2-2, 8-3-2-3), distinct for the first 12 series.
- Corners 2, 3 and 4 px and the type roles are the light mockups' in every theme (Tarik, December 13). Focus width is 2 px
  in every theme.

**Why.** The brief leaves these to the implementer, bounded by the tests: text roles 4.5:1 on every surface in every theme,
7:1 for high-contrast text and icons, 4.5:1 for high-contrast outlines and focus, the chart palette 3:1 on the panel (4.5:1
in high contrast) with no repeats, device kinds distinct from each other and from the accent.

**Cost if wrong.** Colour changes only: every value is one line in `Theme.cpp`, and the tests say at once whether a
replacement still meets its floor.

## Ruling 2: pinned layout heights (Task 0.1)

**Decided.** None changed. Task 0.1 adds the type roles as data; no component reads them yet, so no font size and no pinned
height moved. The full suite passed with every existing height as it was.

**Why.** The brief asks for each moved height to be listed here. There were none.

**Cost if wrong.** None now. When Task 0.2 or later makes components read the type roles, any height that moves is listed
here then.

## Ruling 3: shape of the tokens and of the look (Task 0.1)

**Decided.**

1. The type roles sit in a nested struct, `Tokens::type` (`t.type.body`, `t.type.key`, and so on), not flat on `Tokens` as
   the brief lists them, because the `key` type role and the `key` colour cannot share a name.
2. `Panel::paint` keeps `findColour (ResizableWindow::backgroundColourId)`. The look maps that ID to the `panel` token, so
   under every theme the Panel paints `panel`, and a host look set on the Panel (the "white page" test in `ButtonTests`, the
   host looks in `ContrastTests` and `TableTests`) still decides the Panel's ground.
3. The look sets the V4 colour scheme from the tokens: window background `panel`; widget and menu background `field`;
   outline `border`; default text and menu text `ink`; default fill `muted`; highlighted text `onPrimary`; highlighted fill
   `primary`. It also sets `TextEditor::focusedOutlineColourId` to `focus`, which the scheme would otherwise make the plain
   outline. Every other colour ID comes from that scheme through `LookAndFeel_V4::initialiseColours`.

**Why.** (1) is a C++ name clash. (2) keeps host looks working, which existing tests require. (3) is the smallest mapping
that gives every M3 and M4 component the theme through the IDs they already read; Task 0.2 moves components to tokens.

**Cost if wrong.** (1) A rename in the tests and in later tasks. (2) None while the look maps the window colour to `panel`.
(3) A component reading an ID the scheme maps poorly shows a stock colour until Task 0.2 gives it a token.

## Ruling 4: secondary text under the theme (Task 0.1)

**Decided.** Under an `OpenUILookAndFeel`, the Table and EditableTable header text and the Table pager label use the
theme's `secondaryInk` (`tblSecondaryOf` in `components/Table.cpp`). Under a host look they keep the host's text colour at
the reference's 60%, as before. The `TextBlockTests` `metricTone` check that an untoned subtext is "neutral grey" (red,
green and blue equal) now checks that it is the value line's own ink at the secondary 60%.

**Why.** The light ink is the mockups' warm #1D1E20, not black. At 60% on the warm panel #F4F1EB it measures 4.28:1, under
the 4.5:1 floor that `TableTests::textContrast` enforces for header text; `secondaryInk` measures 6.47:1. No colour scheme
choice fixes this without changing the mockups' ink. For the same reason the ink is not an exact grey, so `metricTone`'s
grey check could not hold; its purpose (an unsigned subtext carries no green or red tone) is kept, and the new check is
stricter about which colour that is.

**Cost if wrong.** Task 0.2 moves every secondary text to tokens anyway; if it chooses another role for table headers, it
changes `tblSecondaryOf` in one place. The `metricTone` change is one assertion.

**Update (Task 0.2, MOO-948).** `tblSecondaryOf` is gone: every secondary text now goes through `theme::secondaryInkOf` (and
every placeholder through `theme::hintInkOf`), defined once in `theme/Theme.cpp`. Under an `OpenUILookAndFeel` they return
the `secondaryInk` and `hint` tokens; under a host look they keep the host's colour at the reference's 60% (labels) or 50%
(placeholders), so the host-look tests are unchanged. `ToneLabel::setSecondary()` replaces `setTone (nullopt, 0.6f)`. The
`TextBlockTests` `metricTone` assertion now compares an unsigned subtext with `tokensFor (light).secondaryInk` instead of
60% of the value's ink.

## Ruling 5: what each non-theme literal became (Task 0.2)

**Decided.** The sunk fill of a Card icon box, a list indicator and an unloaded Image is `ground`; its border is `border`;
a hovered list indicator is `functionKey`; a list or step divider is `hairline`; a step badge is `field` with a `border`
ring; the Switch thumb is `field`; the unchecked-cell warning mark is `warning.accent` with its "!" in `panel`; the
Overlay scrim is `display` at the existing alpha; the Image hover dim is `ink` at 8%. Destructive Buttons and Form, Slider
and metric errors use `danger` (fill `danger.accent`, text on the ground `danger.ink`, text on the fill `onPrimary`). The
Card, Callout and Tag tones are the role tones (`CdKind`, resolved at paint). Code colours: Comment `codeComment`, Keyword
and Preprocessor `codeKeyword`, String `codeString`, Integer and Float `codeNumber`, everything else `codePlain`.
`IconSet`'s stand-in `0xff010203` is a marker the icon is tinted away from, never painted: it is exempt (`literal-ok`).

**Why.** Each is the nearest role the tokens already carry; none needed a new token. The check
`theme_colour_literals` (`cmake/CheckNoColourLiterals.cmake`) keeps it so: no hex colour, `Colours::` name (other than the
two transparent ones) or `Colour::from...` call under `components/` or `render/`, comments and `literal-ok` lines excepted.

**Cost if wrong.** A mapping that reads wrongly in one theme is a one-line change to the token it names. Adding a literal
fails the build's test run, which is the point.

## Ruling 6: selection and focus are shapes, in every theme (Task 0.2)

**Decided.** A chosen OptionCard and a chosen Chip have a 2 px border (a 1 px border that only changed colour before). A focused Button has a 2 px ring in
the `focus` token. Selected code is outlined 2 px in the text colour (`TbEditor` in `components/TextBlocks.cpp`), over the
`codeHighlight` fill. All three apply in light, dark and high contrast, never only in high contrast. Tabs (underline and
heavy label), SwitchGroup (thumb position), CheckBoxGroup (check) and RadioGroup (dot) already differed in
shape. `selectionHasAShapeChange` (high contrast; it counts only pixels that go from clearly ground to clearly ink inside the clicked item, so a tint or a border colour change scores 0) and `focusRingIs2pxAt4point5` (every theme) hold this.
Not covered: Carousel has no dots (it pages with two buttons) and ListItem has no selected state, so neither has a
selection to test.

**Why.** The high-contrast `codeHighlight` fill is #0D2740 on the black `display`, 1.38:1: the fill alone is not a visible
selection. JUCE gives no way to restyle the highlight rectangle (`CodeEditorComponent::paint` fills it privately,
`juce_CodeEditorComponent.cpp:599`), so `TbEditor` strokes the selected character rectangles after the base paint.

**Cost if wrong.** The selection outline is drawn from `getCharacterBounds`, so a selection wider than the visible lines
outlines only the lines on screen; a wrapped line would outline per physical line. The editor does not wrap.

## Ruling 7: disabled text keeps a 3:1 floor in every theme (Task 0.2)

**Decided.** `everyBuiltSampleIsReadable` runs in all three themes. Enabled text, faded text included, must reach 4.5:1 in
light and dark and 7:1 in high contrast. A disabled control keeps 3:1 in every theme.

**Why.** WCAG exempts disabled controls; 3:1 is the readable minimum the suite already used. Faded text is no longer a 60%
wash of ink: it is `secondaryInk` or `hint`, which `ThemeTests::textRolesAre4point5to1` holds at 4.5:1 on every surface.

**Cost if wrong.** Raising the disabled floor is one constant (`ctDisabled`) and may need a disabled token.

## Ruling 8: left as it was (Task 0.2)

**Decided.** The Image keyboard-focus ring (1.5 px, text colour) and the Table border and stripe washes (a fraction of the
ink) are not changed. Slider separator bar (ink at 65%) and the disabled alphas (50%, 35%) stay as alpha of the text colour.

**Why.** None is text read at a body size, and each is a wash of the theme's own ink, so it follows the theme. The
2 px focus ring on the Image is below the 2 px the new test asks of an Input and a Button; the Image was not in the brief.

**Cost if wrong.** A follow-up task moves the Image ring to `focus` at `focusWidth`.

## Ruling 9: the light `hint` token and the callout tone test (Task 0.2, decided by Tarik, Dec 13)

**Decided.** (1) The light `hint` is #6A665E, was #6E6A62 (Ruling 1); the `ThemeTests` pin follows. (2)
`CardTests::calloutTitleTakesTheToneInk` compares the title with `tokensFor (light).neutral.ink` and `.info.ink`, not the
reference's #374151 and #1E40AF.

**Why.** (1) Adding `hint` to the `ground` pairs of `textRolesAre4point5to1` showed 4.25:1 there. #6A665E measures 4.51:1 on
`ground`, 5.07:1 on `panel`, 5.47:1 on `field`, and is still lighter than `secondaryInk`. It departs from the light mockup's
ink by about 2% to meet the 4.5:1 floor. (2) Same intent (the title takes its tone's ink); a banner's ink is now a token.

**Cost if wrong.** (1) Placeholders are one step darker in light; one value and one pin. (2) None.

## Ruling 10: a card slot's injected props reach every descendant (Task 0.5)

**Decided.** A card block sets `RenderContext::cardSlot` for a slot (`adjustSlotContext`), and the standard components read it:
inside a composite body Text and BoldText are `xs`, ListBlock and EntityList `small` (EntityList then shows no header or
footer), TagBlock `sm`, Button `small`; the composite footer changes only lists and buttons; a snippet card's right side is
`xs`. The injected value overrides the component's own prop and reaches every descendant of the slot, because the context is
inherited down the tree. The reference reaches direct children only.

**Why.** The reference rewrites props on the slot's direct children. Here the same effect is a context value, which needs no
walk of the tree and no second copy of each component's props, and it keeps R10: a component whose slot changes updates in
place. Chart height 180 is read from the same field by the chart components (Track 1).

**Cost if wrong.** A Text nested in a Stack inside a composite body is `xs` too, where the reference leaves it at its own size.
Limiting it to direct children means the reconciler clears `cardSlot` for the grandchildren of a slot's children: one line in
`Reconciler.cpp` and the test `cardSlotReachesEveryDescendant` flips.

## Ruling 11: one "write after the pass" helper, two timings kept (Task 0.6)

**Decided.** `render::afterPass (owner, write)` (RenderedComponent.h) queues `write` with `MessageManager::callAsync` and skips
it when `owner` is gone by then. Three callers moved onto it: Modal's held `$var = false` write, EditableTable's held save and
Callout's held dismissal. `Runtime::settleCarries` stays as it is.

When each write ran before this task:

| Caller | Before | Now |
| --- | --- | --- |
| Modal `queueClosedWrite` | `callAsync`, next message-loop turn, SafePointer guard | `afterPass`, same turn, same guard |
| EditableTable held save | `callAsync`, next message-loop turn, SafePointer guard | `afterPass`, same turn, same guard |
| Callout held dismissal (statement closed) | `Timer` at 1 ms, so a loop turn at least 1 ms later | `afterPass`, the next loop turn (at most 1 ms sooner) |
| Callout dismissal after N ms | `Timer`, N ms | unchanged: a real delay is not a write after the pass |
| `Runtime::settleCarries` (Panel, after a pass) | same call stack, straight after the reconcile pass returns | unchanged |

**Why.** The first three are the same thing written three ways (a deferred write that must not touch a destroyed owner). The
fourth must run in the Panel's own stack so that the dirty mark it sets is seen by the pass that follows; a deferred write
would let one more frame show the old value, and it belongs to the Runtime, which owns no component to guard against. So there
are two mechanisms, not one: deferred and guarded (`afterPass`), and immediate (`settleCarries`).

**Cost if wrong.** The Callout write now runs up to 1 ms earlier than the timer did. If a test or host ever needs the old gap, the
Callout can start a 1 ms `Timer` again in `countdown`; nothing else depends on it. Folding `settleCarries` into `afterPass` would
add a frame of lag to carried field values (the Stillness group would show it).

The brief's literal `Slider(label: 5)` form cannot reach the numeric-label branch in `reconcilerTitle`, because the schema refuses a literal number as a label. The test therefore binds a `$n` variable, which the argument check lets through.

## Ruling 12: ListItem is gated while streaming through ctx.streaming (Task 0.6, controller ruling)

**What.** ListItem is gated while streaming through `ctx.streaming`, the same signal as Button: not clickable, not focusable, no activation. Unlike Button it is not dimmed and not `setEnabled(false)`.

**Why.** The reference has no streaming gate on ListItem at all (ListBlock passes onClick unconditionally). Dimming every row on each stream would flash whole lists, and `setEnabled(false)` would take focus from a focused row (R10).

**Cost if wrong.** A user clicks a row that is still streaming and nothing happens, with no visual cue.

## Ruling 13: the ASan use-after-free report is the M3 gate log; no new fix (Task 0.8)

**Decided.** No code change. The heap-use-after-free in `Panel / nestedFlushIsOnePass` was recorded on Dec 12 at 11:04, about
two hours before the Milestone 3 commit (7b1b471, 13:02), by a build whose line numbers match the pre-commit `Panel.cpp`
(`flushForTesting` at line 135, the `reconcile` call at line 221). It is the bug that m3-rulings.md Ruling 29 fixed:
`Panel::reconcileNow` (Panel.cpp:282-288) copies `root` and `entry` into a local `passTree`, so the pass holds its own reference
to the tree. The in-pass writer is the test's `PanelProbe::update` hook calling `panel.setState ("$z", 1)` (PanelTests.cpp:322);
`Runtime::setState` runs `refresh()` inline when no drain is running (Runtime.cpp:81-100, 215-225), which replaces
`Runtime::evaluated`. A component writing a value back from `update()` is legitimate through the R11 API, so the pass, not each
component, must survive it.

Evidence:

| Build | `--test "Panel"` under ASan, `halt_on_error=1` |
| --- | --- |
| HEAD 70a19da, as committed | 16 tests, 0 AddressSanitizer reports, 0 failures |
| HEAD with the `passTree` copy removed (local experiment, reverted) | aborts: heap-use-after-free in `Reconciler::mountValue` (Reconciler.cpp:465) from `Panel::reconcileNow`, freed by `Runtime::refresh` from the `setState` lambda; same stack as the M3 log |
| 2744e0b (Milestone 4) in a temporary worktree | 16 tests, 0 AddressSanitizer reports, 0 failures |

So the existing test is the regression guard under the `asan` preset; it has no normal-build equivalent because freed memory
still holds its old values there, and observing the free would need a hook into `lang::ComponentValue` that nothing else needs.

**Why.** Fixing it again would add a second guard for one bug. Ruling 29's "kept alive for the whole pass" is the shape the code
already has, and every caller (vblank, async update, `flushForTesting`) goes through `reconcileNow`.

**Cost if wrong.** If a pass ever reads the tree through a path other than `passTree` (a new caller of `Reconciler::reconcile`
that passes `runtime->current()` by reference), the free comes back. The `asan` preset over `Panel` shows it at once.

**Open, for Tarik.** `Theme switch / setTheme1000TimesNoGrowth` fails under ASan only ("every component in the tree is the same
object, in the same order"). The one changed entry is `juce::CaretComponent` inside the Input's `TextEditor`: JUCE deletes and
recreates the caret on every look change (`TextEditor::lookAndFeelChanged`, juce_TextEditor.cpp:418-422). In the dev build a
`SafePointer` taken before the switches is null afterwards while the new caret sits at the same address (0x910c81700), so the
pointer comparison passes there only because the allocator reuses the block. None of our components is rebuilt (`replaced` is 0;
counts match). The test's claim is wider than the renderer can keep, which makes it a test defect; changing its expectation is
the owner's call.

## Ruling 14: the theme-switch identity check skips JUCE's recreated caret (Task 0.8 follow-up)

**Decided.** In `Theme switch / setTheme1000TimesNoGrowth` (ThemeSwitchTests.cpp), every `juce::CaretComponent` is removed from both
the before list and the after list before they are compared. A new check requires the number of carets removed before to equal the
number removed after, so a caret that is lost or gained still fails. Every other check in the test is unchanged: `replaced`,
`liveCount`, children, descendants, windows and the open Modal. No JUCE or renderer code changed.

**Why.** `TextEditor::lookAndFeelChanged` does `caret.reset(); recreateCaret();` (juce_TextEditor.cpp:418-422), so the caret under
each Input's `TextEditor` is a new object after any look change. That is JUCE's behaviour, not a rebuild by the renderer. Under the
`asan` preset the new caret gets a different address and the "same object, same order" comparison failed on exactly that one entry;
in the dev build the allocator handed the new caret the old address, so it passed by accident.

**RED proof.** With a temporary line in `Panel::setTheme` that added one extra component on every second call (reverted, not
committed), the dev build failed three checks in this test: "every component in the tree is the same object, in the same order",
"the Panel has the same children" (expected 3, actual 503) and "and the same descendants" (expected 59, actual 559), while "no caret
was lost or gained" still passed. So the check still catches a changed tree; it only ignores the JUCE caret.

**Cost if wrong.** The test no longer watches JUCE-owned carets. If our code ever deleted or replaced a caret on purpose, only the
count check would notice, and it would not notice a swap of one caret for another.

## Ruling 15: the explain-device "try it" Buttons carry no action (Task 4.4, controller ruling)

**Decided.** In `apps/gallery/samples/explain-device.oui` the two "try it" Buttons, "Sweep Cutoff" and "Sweep Resonance", are written
`Button("Sweep Cutoff", null, "primary")`: the action slot is `null`. They draw and take a click like any Button, and a click does nothing.
They do not borrow another sample's action (`@ToAssistant`, `@Set`, `@Reset`).

**Why.** The tool that sweeps a control (`sweep_control`) arrives in Milestone 7. Until then there is nothing real for a click to do, and
borrowing `@ToAssistant("Sweep Cutoff")` would send a request into a chat that does not exist in the gallery. A button that looks live but
does nothing is a smaller lie than one that sends a request nobody answers, and the sample is a picture of the lesson screen, not the lesson.

**Also decided, same task.** The sample's facts come only from the synth section of `docs/plans/m7-device-descriptions-draft.md` (the signal path,
the "Says" and "Listen for" text, the timing note and the "under the hood" line). Nothing marked NOT IN SPEC appears as fact. It is
not a component, so it has no snapshot baseline. Its file name starts with a lowercase letter, which the byte-ordered `file(GLOB)` sorts
after every component sample, so it never becomes the first sample that contains a component and the 32 "borrows" lines are unchanged
(checked: 82 of 82 in light, dark and contrast, 50 distinct pictures, same as before the sample).

**Cost if wrong.** If someone later renames the file to start with a capital letter, it could sort ahead of Form, Accordion or Chips and take
over the Buttons, Stack and TextContent baselines, and the snapshot test would fail on pixels. The M7 task that wires `sweep_control` must
replace the two `null` actions; until then a click on them is silent.
