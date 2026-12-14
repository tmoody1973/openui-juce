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
`CompositeCardItem`'s `footer: {price, button}` never rendered. The card tells price from button by whether the child holds a button (not by the object's keys), so the
price is above the button whatever order they were written in. Code order (`footerParts()`): every child that holds a `juce::Button` goes last, in written order; the rest keep their written order above it. The keys are not read.

**Why.** The footer is the only object-valued slot in the library; the change is five lines and only runs when a slot holds an object.
**Cost if wrong.** A future component whose slot is an object of components and which wants them left unmounted would have to say so. None does today.

## Ruling 11: card looks in the three families, from the reference source (Task 3.6, fix rounds 1 and 2)

**Decided.** Values come from `tools/export-library/node_modules/@openuidev/react-ui/dist/layered/styles/` (minified, one line per file, so the
selector is cited). Colours go through theme tokens: highlight-subtle is `panel`, highlight is `field`, foreground is `panel` (the Visual bottom panel is the one place it is drawn `field` instead, see that bullet), sunk-light is `ground`.
The reference's radii (12 and 16) become `radiusLarge`, and its 10 px panel radius `radiusMedium`.

- Context (`contextCardBlock.css`): 12 px padding, gap 18 (`space-l`), top slot minimum 24, no border, a 16 px chevron at 0.7
  (`.openui-context-card__chevron`). Background: `--static` is highlight-subtle (`panel`); `--clickable` and `--variant-gray` are highlight (`field`),
  and `--variant-gray` overrides `--static`, so a static card with bgColor "gray" has the stronger tint. The schema's bgColor enum is `["gray"]`
  only: info, success, warning and danger are not in the schema, so they are not drawn. With an image: overlay `--openui-overlay`, 0.4 on a light
  theme and 0.6 on a dark one, chosen by `Tokens::dark` (`--variant-image::before`); the title is white at 0.6 (`--variant-image .title-text`).
  The Tag over an image is a black 0.4 pill (`display` at 0.4) with light text (`displayInk`), size sm whatever the model wrote, and a 2 px
  backdrop blur under it. A Tag on a plain Context card keeps the Tag the model wrote.
- Composite (`compositeCardBlock.css`): 12 px padding plus a 1 px border, gap 12 between header, body and footer, body children 12 apart
  (`.openui-composite-card__body { gap: space-m }`), footer children 8 apart (`space-s`), footer pinned to the bottom (`margin-top: auto`). Static
  background is sunk-light (`ground`); clickable is foreground (`panel`) with `border-interactive` (the stronger border). No chevron.
- Visual (`visualCardBlock.css`): min height 280, background highlight-subtle (`panel`) whether clickable or not, a 1 px border that is
  `border-interactive` whenever the card is clickable (not only on hover), the gradient 0.12 to 0.56 (`::after`, unconditional: painted over the plain
  background as well as over a picture), top row padding 12 and minimum 24, the 24 px chip at black 0.4 with a 16 px chevron, bottom panel margin 12
  and padding 8 by 10 (`__bottom`). The bottom panel is drawn in `field`, not in the foreground token's `panel`: a deliberate deviation, because here the card's own ground is already `panel` and a `panel` bottom would vanish into it. The Tag in the top row
  is the same dark pill as the Context one (always, as `__tag .openui-tag` forces size sm on rgba(0,0,0,.4)), with a 2 px backdrop blur under it
  and under the chip.
- Hover and resting shadow. A clickable Context, Composite or Visual card, and the Task 3.5 Snippet and Overview items, scale to 0.995 about their
  centre on hover (`:hover { transform: scale(0.995) }`, `setTransform`, so neighbours and layout do not move). A clickable Visual card zooms its
  picture to 1.04 (`--clickable:hover::before`). Resting shadows: Composite `--openui-shadow-m`, Visual `--openui-shadow-s`, Snippet `--openui-shadow-s` (`snippetCardBlock.css`, `.openui-value-card--clickable`) and Overview `--openui-shadow-m` (`overviewCardBlock.css`, `.openui-overview-card--clickable`), clickable and not hovered
  (hover sets `box-shadow: none`), drawn by the block under the cards through `paintRestingShadow` (`components/RestingShadow.h`, shared with the
  charts' tracks and segments at Merge 3), with the CSS layers `0 dy blur -2px` and the light and dark alphas of `openui-defaults.css` line 1 (shadow-s
  .02/.04 light, .06/.10 dark; shadow-m .025/.05 light, .08/.12 dark). Which set is which is read from the selectors (`:root` holds the light values, `@media (prefers-color-scheme: dark)` and `:root[data-openui-theme=dark]` the dark ones); the values are not confirmed against a rendered page, so their strength next to a browser is unmeasured (charts re-review B-4), as `RestingShadow.h` says. The strength reads from the theme (`Tokens::dark` picks the set, `Tokens::shadowScale` multiplies it: 1, and 0 in high contrast),
  so one token flattens every shadow (Task 4.2 decides whether the faint shadows stay).
- Blur: `Image::applyGaussianBlurEffect` swaps red and blue in a copy on macOS (measured), so the backdrop blur uses the software
  `ImageConvolutionKernel::createGaussianBlur (2)` (sigma 2, as `blur(2px)`) on a cached ARGB image of what the card paints behind the pill. The cache
  key is the picture's pixel data, the pill area, the zoom, the wash alphas and the theme colour, so a resize, a new picture or a theme change redraws it.
- Known limit: the shadows are drawn by the block, so they are clipped at the block's own edge (the last row's bottom shadow is cut; in the gap
  between rows it shows). The hover pivot is the card's centre when the mouse enters.

Tests: `contextTintsAndInk`, `compositeBodyGapTintAndFooterOrder`, `visualTintAndBorder` (pixel probes against tokens); `CardLook`:
`visualGradientOverPlainBackground`, `tagOverImageIsADarkPillWithLightText`, `backdropBlurUnderTheTag`, `hoverScalesClickableCardsOnly`,
`visualImageZoomsOnHover`, `restingShadowsOnClickableCardsOnly`, `restingShadowHelperReadsTheCitedAlphasThroughTheTheme`.
Earlier versions of this ruling guessed the body gap at 8, left bgColor "gray" as a no-op, used a fixed 0.4 overlay, left the Tag alone and skipped the
gradient over plain cards, the blur, the hover scale and the shadows; the source says otherwise.

## Ruling 12: a Button inside a Composite card fires only its own action (Task 3.6, divergence from the reference)

**Decided.** The reference fires both the Button's action and the card's (the card's `onClick` is on an ancestor `div` and Button does not stop
propagation). Here a Button in a card slot runs its own action and the card's does not, as for every other card (Ruling 9). **Why:** two actions for
one click would send two messages to the assistant, one of them about a card the person was not aiming at. In real JUCE dispatch the Button takes the
mouse-up and the card never hears it, so this holds by dispatch itself; the `originalComponent` guard in `CardItemBase::mouseUp` is a second line of
defence. `compositeButtonFiresOnlyItsOwnAction` mounts the real Button through `mountSlot`, hit-tests with `getComponentAt`, runs the Button's click, and
exercises the guard with a mouse-up whose `originalComponent` is the Button (JUCE has no offscreen API for the whole dispatch). **Cost if wrong:** a
prompt that relies on the card action firing after the Button would need the Button's action to say so.

## Ruling 13: Modal, Button and DatePicker nesting in a Composite card (Task 3.6, Review Focus 4; rewritten to spec 8.4 in fix round 2)

**Decided: the spec decides.** `spec/language.md` 8.4: "A slot that takes only components (every option of its schema is a `$ref` to a component)
accepts any component. Data there (an object, array, string, number, or boolean) is a `type-mismatch`, and the value is left out." The reference
lang-core agrees (`validateElementPosition` returns false for a `$ref` or `anyOf` slot; only data in a component slot is flagged). So a Modal or a
Button written in `CompositeCardItem.body`, and a DatePicker written straight in `Modal.children`, are accepted and mount. The vendored schema's list
of allowed children is a hint to the model, not a filter.

**Root cause of the earlier drop (found by printing the slot checks, fix round 2).** `CompositeCardItem.body` lists AreaChart, BarChart and LineChart,
which no component on this branch registers. `SchemaContext::fromSchema` took the component names from the exported `properties`, so a `$ref` to an
unregistered chart was not a component ref, the slot was not component-only, and the Modal was matched against the `anyOf` list and failed. It was
an artefact of a partial registry, not of the schema: with all 82 registered the slot is component-only. **Fix:** the registry export lists the
standard components it carried over without registering in a top-level `x-unregistered-components` array (absent once all 82 are registered), and
`fromSchema` adds them to `components`. A host that registers only some components now gets spec 8.4 behaviour.

Tests: `datePickerInModalInCardBlock` (a static Modal, Form and DatePicker in the body mount, no diagnostic, no desktop window),
`buttonInCompositeBodyIsAccepted`, `datePickerDirectlyInModalIsAccepted`, `dataInAComponentOnlySlotIsDropped` (a string in the body is
`type-mismatch /body/1`, the rest renders), and `datePickerInModalThroughRuntimeReference` (a `$show`-dependent Modal opens its overlay with the date
popover above it; this also matches lang-core). Before the fix the first three emitted `type-mismatch CompositeCardItem /body/1` and
`type-mismatch Modal /children/0` (printed from `itemFits`: `componentOnly=0`, the slot's unregistered refs were AreaChart, BarChart, LineChart).
Fixture runner and `prefix_stream` still pass (59 of 59).

## Ruling 14: a card scrolls into view for Tab and for a direct focus move, not for a mouse click (Task 3.6, from the Task 3.5 review; revised in fix round 1)

**Decided.** `CardBlockLayout::focusMovedTo (focused, cause)` scrolls the strip when `cause` is `focusChangedByTabKey` or `focusChangedDirectly`. A mouse
click (`focusChangedByMouseClick`) does not: a click on a half-visible card used to scroll it from under the pointer, and the click was dropped. A screen
reader moves focus with `focusChangedDirectly`, so an out-of-view card it lands on is brought into view. Cost: a program that grabs focus on a card
(`grabKeyboardFocus`) also scrolls it; no component in the renderer does that today. `focusChangedDirectly` also fires when a window is re-activated and focus
returns to the card that held it, so a card that was scrolled out of view while the window was in the background is brought back into view then. The hook is a `CardBlockView` method so a test can call it
offscreen; `scrollIntoViewOnlyForKeyboardFocus` checks click (no scroll), direct (scroll), Tab (scroll) and null.

## Ruling 15: an image ContextCard reads before and after its picture; Show All is a small primary Button (pre-merge round, MOO-951)

**Decided.** Readable text outranks the exact strength of the reference overlay. (1) Until the picture has decoded, and when it fails, the image variant
paints an opaque `display` ground (the theme's near-black, black in high contrast) under the overlay, so the light ink never sits on the light panel.
(2) With the picture loaded, the light-theme overlay is 0.5, not the reference's 0.4. (3) `ImageGallery`'s Show All is the shared button face in the
reference's variant and size (`ImageGallery.js` line 41: `<Button variant="primary" size="small">`; `imageGallery.css` `.openui-gallery__show-all-button`:
absolute, bottom 5px, right 5px), and it is raised above the tiles.

Deviation from `contextCardBlock.css` (`.openui-context-card--variant-image::before { background: var(--openui-overlay) }`, 0.4 light and 0.6 dark):

| State | Reference | Ours | Contrast before | Contrast after |
| --- | --- | --- | --- | --- |
| Pending or failed, light | overlay over the light panel | `display` ground, overlay on it | title 1.73:1, body 2.39:1 | title 6.44:1, body 16.6:1 |
| Pending or failed, high contrast | overlay over the panel | black ground | 2.85:1 (needs 7) | 21:1 |
| Loaded, light (canned 0x3366cc picture) | overlay 0.4 | overlay 0.5 | title (60% ink) 4.09:1 | title 4.53:1, body 9.6:1 |
| Loaded, dark | overlay 0.6 | unchanged | 5.0:1 | 5.0:1 |

Show All before: a plain `TextButton` painted by the host look and covered by the last tile (children were added after it), measured 3.11:1 in light and
3.91:1 in high contrast over the picture. After: the primary Button face, 32 px high, above the tiles, its own fill under its ink (4.5:1 and 7:1 by the
face's own fill search).

Cost: 0.5 passes by 0.03 on the canned picture only; a bright real photograph can still sit under the title at less than 4.5:1 (the reference has the
same weakness). Tests: `Contrast` now measures every sample that has an image URL twice, picture pending and picture loaded; `CardLook`
`contextImageVariantFollowsTheSourceNotTheDecode` pins the placeholder ground and its contrast, `overlayFollowsThemeBrightnessNotPointerIdentity` pins 0.5.
