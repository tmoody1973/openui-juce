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
