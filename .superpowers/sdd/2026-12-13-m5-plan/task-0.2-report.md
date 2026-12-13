# Task 0.2 report (MOO-948): tokens in every component; colour-literal check; contrast in every theme

Status: DONE. Both concerns resolved by Tarik (Dec 13): CardTests callout test now compares with `tokensFor(light)` tone inks;
light `hint` is #6A665E and its ThemeTests pin follows (Ruling 9). `ctest --preset dev`: 8 of 8. Committed.

## Implementation
- `cmake/CheckNoColourLiterals.cmake` and ctest `theme_colour_literals` (tests/CMakeLists.txt): scans components/ and render/,
  skips comments and `literal-ok` lines, reports file:line.
- theme/Theme.h/.cpp: `secondaryInkOf`, `hintInkOf` (token under OpenUILookAndFeel; host look keeps 60% / 50% alpha).
- ToneLabel.h: `setSecondary()`, `setRole()`; re-derived in lookAndFeelChanged and parentHierarchyChanged.
- Forms (error = danger, icon re-tint), Images, Table, EditableTable(+Cells), Lists, Cards (CdKind tones resolved at paint,
  icons re-tinted in both hooks), TextBlocks (code tokens, TbEditor selection outline, copy icon), SliderComponent,
  Buttons (danger, onPrimary; 2 px focus ring in `focus`), ChoicePills (2 px selected card border, secondary subtitle),
  SwitchLookAndFeel.h (thumb `field`, description secondaryInk), TextFields (hint), IconSet (literal-ok), OverlayHost (display scrim).
- Carried items: 1 wired (`codeHighlight`); 2 done (`tblSecondaryOf` removed, host fallback kept); 3 added to ThemeTests
  (fails, see Concerns); 4 done (outline in all themes, Ruling 6); 5 done (metricTone uses `secondaryInk`).
- Rulings 5 to 8 appended to docs/plans/m5-rulings.md (Ruling 4 updated).

## Tests
- Contrast: `everyBuiltSampleIsReadable` x light/dark/highContrast (4.5, 7.0 in high contrast, disabled 3.0): pass.
  25 samples, 165 texts each. `selectionHasAShapeChange` (high contrast): Tabs 469, Chips 89, OptionCards 904, SwitchGroup 136,
  CheckBoxGroup 19, RadioGroup 120, CodeBlock 426 differing px (floor 12). `focusRingIs2pxAt4point5`: 2 px; 6.10:1 light,
  8.01:1 dark, 8.95:1 high contrast, Input and Button.
- Not tested: Carousel (no dots exist: it pages with two buttons) and ListItem (no selected state).

## TDD evidence
- RED 1: `ctest --preset dev -R theme_colour_literals` failed listing ~40 hits (Buttons.cpp:82, Cards.cpp:44-49, Forms.cpp:42 ...).
- RED 2: first run of `focusRingIs2pxAt4point5`: "Button: focusing changes the pixels at the edge" failed (no ring), all themes.
  OptionCards selection was 8 px (below the 12 px floor) before the 2 px border.
- Honest gap: the readability and CodeBlock/Tabs/Chips tests were written after the token work (the tree did not build
  mid-change), so they were never red against the old code. GREEN: contrast 30 of 30 cases; theme_colour_literals passes.
- Literal-check proof of the scratch kind was done once on the old tree (red with line numbers); not repeated after the fixes.

## Concerns (need a decision)
1. `CardTests::calloutTitleTakesTheToneInk` pins the old literals (neutral 0xff374151, info 0xff1e40af). Tone inks are now
   `tokensFor(light).neutral.ink` (0xff1d1e20-ish) and `info.ink`. This expectation must change; the rules forbid me changing
   another test's expected value. Fix: compare with the tokens (3 lines). Auto mode denied the edit.
2. Carried item 3 fails for real: light `hint` (#6E6A62) is 4.25:1 on `ground`. #6A665E gives 4.51:1 on ground (5.07 panel,
   5.47 field). But `ThemeTests` also pins "light hint is 6E6A62" (Ruling 1), so changing the token breaks that pin.
   Decide: change token + pin (Ruling 1 update), or drop `hint` from the `ground` pairs.
3. No em dashes; files stay under 800 lines (Cards.cpp, TextBlocks.cpp checked).

## New JUCE citations (juce_gui_extra/code_editor)
juce_CodeEditorComponent.h: getDocument L72, getFirstLineOnScreen L94, getNumLinesOnScreen L91, getCharacterBounds L117,
getSelectionStart/End L125/L128, selectAll L176, highlightColourId L307; .cpp paint L574-611 (highlight fill L599).
juce_RectangleList.h: addWithoutMerging L189, toPath L494.

## Update after Tarik's decisions
- Edits applied: Theme.cpp hint 0xff6a665e; ThemeTests pin; CardTests callout test. Ruling 9 records both (decided by Tarik, Dec 13; #6A665E departs from the mockup ink by about 2%).
- Result: build ok; ctest 8 of 8 (render_tests 94 s). TDD gap stands: readability and shape tests were written after the token work.

## Fix round 1 (review findings: slider error colours, chips selection shape)

### Changes
- `SliderComponent.cpp`: new `retintError()` sets the error text (danger.ink) and both box outlines (danger.accent when bad, else transparent) from `themeOf(*this)`. Called from `lookAndFeelChanged`, `parentHierarchyChanged`, the constructor and `showControls`. The bad state is kept in `badBox[2]`.
- `ChoicePills.cpp`: a selected Chip now draws a 2 px border (inset 1 px), as a selected card does. Unselected stays 1 px. Same in every theme.
- `ContrastTests.cpp`: `selectionHasAShapeChange` now counts only pixels that go from clearly ground (under 0.25 of the ground-to-ink luminance span) to clearly ink (over 0.75), or back, inside the clicked item only (`ctShapeDifference`), after `unfocusAllComponents()` before each snapshot. A tint, a border colour change, hover or focus wash scores 0.
- `SliderTests.cpp`: new test "Slider error: text and outline follow the theme" (dark, high contrast, light).
- `docs/plans/m5-rulings.md`: Ruling 6 no longer lists Chips as already shaped; says a Chip and an OptionCard get a 2 px selected border, and describes the tightened test.

### RED before the fix
- `render_tests --test Sliders`: 4 failures (error text and outline, dark and high contrast).
- `render_tests --test Contrast` with the tightened test: `Chips: selecting changes only colour in high contrast (0 px differ)`.

### GREEN after the fix
- Chips now 164 px; OptionCards 880, Tabs 142, SwitchGroup 122, CheckBoxGroup 14, RadioGroup 52, CodeBlock 416. Contrast and Sliders groups pass.
- `ctest --preset dev`: 8 of 8 passed (render_tests 96.68 s).
