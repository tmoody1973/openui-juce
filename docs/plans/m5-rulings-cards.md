# Milestone 5 rulings, Track 3 (cards family)

Decisions made while carrying out Track 3 of the Milestone 5 plan (`docs/plans/2026-12-13-m5-plan.md`). Each entry gives what was
decided, why, and what it costs if it turns out wrong.

## Ruling 1: out-of-range and malformed dates are unset (Task 3.2, MOO-951)

**Decided.** `parseIsoDate` accepts only a strict `YYYY-MM-DD` string (ten characters, digits only, a real calendar date) from
1900-01-01 to 2100-12-31. Anything else, including "1850-01-01", "2101-01-01", "2026-1-1", a padded string or a datetime, is none.
`fieldText` treats none as unset, so the field shows the placeholder ("Select a date", or "Select a range" when the range has no
valid `from`). Nothing throws and nothing is written back: the program's own text stays in the state store until the person picks.

**Why.** The reference hands model text straight to the calendar and would throw in its formatter on a bad date (research 15.2);
Review Focus 4 requires no crash and an unset display. Unset is the one state every caller already handles.

**Cost.** A model that writes a year outside 1900 to 2100 sees an empty field, not an error. Revisit if diagnostics for it are wanted.

## Ruling 2: value shapes and range edge cases for `fieldText` (Task 3.2)

**Decided.** A single value is a string. A range value is an object `{from, to}` of two ISO strings (the reference's `{from, to}`
shape as text). A string given in range mode, or an object given in single mode, is unset. In a range, a valid `from` with a missing
or invalid `to` shows one date; `to` earlier than `from` is shown as written ("A - B"); no `from` is "Select a range" even when `to`
is valid.

## Ruling 3: keyboard moves clamp to the window (Task 3.2)

**Decided.** `moveDay` and `moveMonth` clamp to 1900-01-01..2100-12-31. `moveMonth` keeps the day of month where the target month has
it, else uses that month's last day (Jan 31 + 1 month = Feb 28, or Feb 29 in a leap year). At the window's ends a move that would
leave it lands on the nearest in-window month with the day kept (1900-01-15 minus one month stays 1900-01-15).

## Ruling 4: range clicks in the DatePicker (Task 3.3, MOO-951)

**Decided.** In range mode the first click writes `{from}` only (Ruling 2 shows it as one date). A second click on or after `from` writes
`{from, to}`; a second click before `from` swaps them, so `from` is always the earlier day. A click on a complete range starts a new one
(`{from: clicked}`). A click on the same day twice writes `{from, to}` with equal days, shown as one date. In single mode every click
writes the ISO string. The popover stays open after a pick in both modes (the reference does not close it).

## Ruling 5: the anchor click toggles, and focus returns on Escape (Task 3.3, carried from 3.1)

**Decided.** A click on the DatePicker field while its calendar is open closes it and does not reopen it. The overlay host's scrim covers
the anchor, so the click reaches the scrim, which dismisses; a direct `mouseDown` on the field (no scrim) also toggles. Escape or a click
outside closes the popover and returns keyboard focus to the field; a focus move to any component outside the field and its calendar
closes it without taking focus back. The calendar's own month and year menus do not count as outside while open.

**Why.** Toggle is what a person expects from a drop-down, and the scrim makes it the only behaviour that needs no special case.

## Ruling 6: the EditableTable `date-single` cell (Task 3.3)

**Decided.** Return, F2 or a real mouse click on a `date-single` cell that is being edited opens the same Calendar, anchored on the cell's
text editor, with the cell's text as the selection. A pick sets the cell to that ISO date, ends the edit and closes the popover. Escape or
a click outside closes the popover and cancels the edit (the cell keeps its text). Typing a character starts a plain text edit with no
popover. With no overlay host the cell stays a text cell. While the popover is open, the table's own blur and outside-click handling stand
down, because the calendar takes the keyboard focus and its clicks belong to the host.

## Ruling 7: today's ring is neutral, not the accent (Task 3.3 fix round 1)

**Decided.** The calendar marks today with a 1.5 px outline in `secondaryInk`, not `accent`. Decision 008 keeps the accent for whatever is
live or just changed; today is neither. The heavier line (not colour alone) is the cue that survives the high-contrast theme. The selected
day keeps its filled `primary` look, so the two never read alike.

## Ruling 8: metric trend tone, number text and the strike line (Task 3.4, MOO-951)

**Decided.** The trend of MetricIndicatorInline and MetricIndicatorWithStrikethrough prints `+n%` for `up` and `-n%` for `down`, with `n` formatted by
`lang::toJsString` (the evaluator's JavaScript number printer: 12.5 is "12.5", 3 is "3", NaN and Infinity by name, no integer cast). An unknown direction
or a non-number value drops the trend node. Tone follows the direction: up reads the `success` token ink, down the `danger` token ink, and a value of
zero (or NaN) reads the `neutral` token ink, because "no change" is neither good nor bad. Inks come through `ToneLabel::setRole`, so a theme switch reaches
the live label. The orange accent is not used. The struck `previousValue` is drawn by hand: a 1 px horizontal line the width of the measured text, at
0.35 of the font's ascent above the baseline (about the x-height middle where a CSS line-through crosses), in the theme's secondary ink, painted over
the children. Every update sets or clears every slot (value, previousValue, trend, subtext), so no earlier program's text or strike stays behind.

**Why.** The reference colours by direction only; the zero case is the brief's, and a green "+0%" would claim a gain that is not there. The 0.35 rise is a
reading of JUCE's metrics, not a measurement of a browser; the test holds it between 0.2 and 0.6 of the ascent.

Ruling 8 addendum (fix round 1): the strike is drawn per wrapped line (one line per baseline of the previousValue
layout), each from the first to the last glyph of that line and clamped to the label's box. Wrapped rows of the metric
row are separated by the same gap as items within a row (CSS gap applies on both axes).

## Ruling 9: row configuration edge cases, and where the carousel strip lives (Task 3.5, MOO-951)

**Ruling.** `rowConfiguration (n, maxPerRow)` returns no rows for n <= 0 and `[1]` for n = 1, whatever maxPerRow is. The early return is needed: the
reference formula for n % 3 == 1 counts floor ((n - 4) / 3) rows of three, which is -1 for n = 1. With three per row, n = 2 is `[2]`: the n % 3 == 2
branch inserts a pair at index ceil (len / 2) of zero rows of three. Verified values for 3 per row, n = 1 to 10: 1; 2; 3; 2,2; 3,2; 3,3; 3,2,2; 3,2,3;
3,3,3; 3,3,2,2. For 2 per row: pairs, with a lone last card when n is odd.

**Carousel placement.** The fixed-width strip with 48 px edge fades lives in `CardBlockLayout` (its own `juce::Viewport`), not in `Carousel.cpp`. The plain
Carousel pages one slide at a time with buttons (Ruling 26 of M4); the card strip scrolls freely and has no buttons, so the two share no behaviour and the
Carousel tests are untouched. The fade is a gradient from the panel ground painted over the strip (JUCE has no mask-image); the reference's hover scale
and shadow are skipped.

**Chevron and clicks.** A Snippet card shows the chevron only when it is clickable and has no rhs (the reference shows rhs or chevron). An Overview card shows it
in the top row whenever it is clickable. Slot children of a card pass their clicks to the card; a Button inside keeps its own, and a mouse-up that began
in one never runs the card's action. The legacy action shape is only exercised by `withItemContext`; a card is clickable only when the action is an action plan.

## Ruling 10: an object literal slot value mounts its components (Task 3.6, MOO-951)

**Decided.** `Reconciler::mountValue` now walks a plain object value (not a component) in a slot and mounts the components found in its properties, in written
order, each at the object's address plus its key (`k0/footer/price`). Before this a slot value that was an object was ignored, so the Button and price in
`CompositeCardItem`'s `footer: {price, button}` never rendered. The card tells price from button by the object's keys (`price` first, then `button`), so the
price is above the button whatever order they were written in.

**Why.** The footer is the only object-valued slot in the library; the change is five lines and only runs when a slot holds an object.
**Cost if wrong.** A future component whose slot is an object of components and which wants them left unmounted would have to say so. None does today.

## Ruling 11: card clicks, images and text colours in the three families (Task 3.6)

**Decided.**
- Context: the title is a string (own label, secondary ink, 14 px) or a Tag (mounted); the body is plain text, 16 px bold (weight 560 is JUCE Bold). No title
  string and no Tag means no title node and no 24 px slot. `bgColor` "gray" is the card's default tint here, so it changes nothing. The card is `field` when
  clickable and `panel` otherwise (the "highlight" and "highlight-subtle" steps), with no border, and a 16 px chevron at 0.7 opacity.
- A background image is decoded by `ImPicture` (the Task M4 loader) but painted by the card, clipped to `radiusLarge`, under a 40% overlay of the `display`
  token (Context) or a vertical gradient from 12% to 56% (Visual). While it is loading or after it fails the card shows its plain fill and its normal inks.
  Text over a shown image is the `displayInk` token (white in every theme), re-derived on every look change.
- Visual: the tag is whatever Tag the model wrote; the reference forces size `sm`, a black 40% pill and white text, and the card does not restyle a Tag it
  does not own. The chevron sits in a 24 px `display` 40% chip. The body panel (`panel` token, `radiusMedium`, 8 px by 10 px padding) exists only with a body.
- Composite: 12 px padding and a 1 px border (13 px), gap 12 between header, body and footer, 8 px between body children and footer children. The footer is
  pinned to the bottom. A clickable card has the stronger (secondary ink) border instead of a chevron.
- Radii come from `radiusLarge` (4 px), not the reference's 12 and 16; the reference's 10 px panel is `radiusMedium`.

## Ruling 12: a Button inside a Composite card fires only its own action (Task 3.6, divergence from the reference)

**Decided.** The reference fires both the Button's action and the card's. Here a Button in a card slot runs its own action and the card's does not, as for
every other card (Ruling 9). **Why:** two actions for one click would send two messages to the assistant, one of them about a card the person was not aiming at.
Tested through the real Button component mounted with `mountSlot` (`compositeButtonFiresOnlyItsOwnAction`): the test hit-tests with `getComponentAt`, runs the
button's click, then gives the card the mouse-up as the deep listener would hear it (`originalComponent` the button); JUCE has no offscreen API for the whole
dispatch. **Cost if wrong:** a prompt that relies on the card action firing after the Button would need the Button's action to say so.

## Ruling 13: a DatePicker in a Modal in a card block (Task 3.6, Review Focus 4)

**Decided, by test `datePickerInModalInCardBlock`.** A Modal is accepted in a CompositeCardItem body by the vendored schema. A DatePicker reaches a Modal only
through a Form and FormControl (the Modal's children list has none directly; the direct form is the R9 drop, `type-mismatch /children/0`). With the Form the
Modal opens in the Panel's overlay host, the date field inside it opens its calendar popover in that same host above the modal, and no desktop window is
created. A Button written directly in a Composite body is dropped by R9 (`type-mismatch /body/0`); the rest of the card renders.

## Ruling 14: a card scrolls into view only for Tab focus (Task 3.6, from the Task 3.5 review)

**Decided.** `CardBlockLayout::focusMovedTo (focused, cause)` scrolls the strip only when `cause` is `focusChangedByTabKey`. A mouse click on a half-visible card
used to scroll it from under the pointer, and the click was dropped. The hook is the `CardBlockView` method so a test can call it offscreen.
