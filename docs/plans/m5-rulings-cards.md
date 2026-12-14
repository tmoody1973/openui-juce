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
