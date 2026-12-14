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
