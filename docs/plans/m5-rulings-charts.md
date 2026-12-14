# Milestone 5 rulings: charts (Track 1)

Decisions made while building the chart family (Milestone 5, Track 1, MOO-949). Each entry gives what was decided, why,
and what it costs if it turns out wrong. Where the brief and the reference research disagree, the research wins for
reference behaviour and the brief wins for our own additions (series marks, the theme cache drop). Reference paths are
under `tools/export-library/node_modules/@openuidev/react-ui/src/`.

## R-C1: the hover hit test is `targetAt`, not `hitTest` (Task 1.2)

**Decided.** The brief names the subclass hook `hitTest (Point) -> HoverTarget`. `juce::Component::hitTest (int, int)` is
virtual; a second `hitTest` in a subclass hides it and trips `-Woverloaded-virtual`, and a chart that overrode the wrong
one would stop receiving clicks. The hook is `targetAt (Point<float>, Rectangle<float> plot) const`.
**Cost if wrong.** A rename in every chart subclass.

## R-C2: x labels never angle under the OpenUI wrappers (Task 1.2)

**Decided.** `planXLabels` ports `layoutXAxisLabels` in full, angled variant included, but angles only when asked
(`XLabelOptions::angled`). The wrappers render condensed charts with `tickVariant` defaulting to `"singleLine"`
(`Charts/BarChart/BarChart.tsx:92`), so the reference never angles there; ChartFrame thins and truncates instead. The brief
says "-45 degrees when widest > slot - 8"; the research wins.
**Cost if wrong.** One flag in `ChartFrame::paintXLabels`.

## R-C3: data shaping skips two JavaScript quirks (Task 1.2)

**Decided.** `buildChartData` keeps series in first-seen order. JavaScript object key order puts integer-like keys
(`"2024"`) first, and a series named `category` collides with the row's own category key; neither is reproduced. A label
list with no series still draws axes (the rows exist); a series with an empty `values` list never appears, as in
`helpers.ts`, where a key is set only at rows below `values.length`.
**Cost if wrong.** A series named like a year would sort differently from the web renderer.

## R-C4: the empty state is drawn at chart height (Task 1.2)

**Decided.** With no rows, ChartFrame paints "No data available" centred in secondary ink at the chart's height
(`chartBase.scss` empty state). The wrappers render nothing for missing props; a native component that vanishes mid-stream
would make the panel jump, so we keep the space.
**Cost if wrong.** 296 px of space for a chart the model never fills.

## R-C5: the row legend wraps and shows every entry (Task 1.2)

**Decided.** DefaultLegend wraps entries left to right into rows (swatch 10, gap 6, 12 between entries, 6 between rows)
and shows all of them; it has no "show more". Its alignment is not settled by the research, so it is left aligned. The
stacked legend follows `stackedLegendLayout.ts`: more than 6 entries show the first 6 and a "Show more" / "Show less" row;
6 or fewer show all. The reference's scrollable mode (wide and few) shows all rows too, so the legend grows instead of
scrolling. Beside the chart from 400 px wide (ChartWithStackedLegend), below it otherwise.
**Cost if wrong.** A long row legend takes several rows of height.

## R-C6: tooltip numbers are en-US (Task 1.2)

**Decided.** `formatTooltipValue` reproduces `toLocaleString()` in en-US (comma grouping, at most three decimals, half up
from the shortest decimal form). The host's locale is not consulted, so a snapshot is the same on every machine.
**Cost if wrong.** A user in another locale sees en-US grouping.

## R-C7: axis titles and the legend sit outside the chart body (Task 1.2)

**Decided.** The chart body (axes, grid, plot, x labels) is exactly `chartHeight()`: 296 by default, the `height` prop when
given, 180 in a composite card body for Area, Bar and Line (m5-rulings.md Ruling 10; the slot wins over the prop). The y
title row above it and the x title and legend below it add to the preferred height, as the wrapper's flex column does.
**Cost if wrong.** A chart with a legend is taller than the reference's 296.

## R-C8: the tooltip collapses to five rows and says so (Task 1.2)

**Decided.** Over 10 items the tooltip shows the first 5 and the line "Click to view all {n-5}"; the line is text only,
since clicking through to the full list is a portal feature with no native counterpart in this task. Two items or fewer
stack name over value. A truncated x label shows its full text on hover (CondensedXAxis.tsx:109-113, research 1.1.4): the
hover box is the label's clamped box across the axis band, and the tooltip uses the data tooltip's box, placement and
theme, wrapped to at most 240 px. A label that fits has no tooltip. The label text itself stays on its category centre,
pushed only as far as keeps it inside its box, as the reference does (review round 1).
**Cost if wrong.** Rows 6 and on of a dense tooltip are unreadable until a later task adds the full list.

## R-C9: the base caches nothing from the theme (Task 1.2)

**Decided.** ChartFrame reads colours, marks and fonts from `themeOf (*this)` during paint and stores none of them.
`lookAndFeelChanged` and `parentHierarchyChanged` call the subclass's `dropThemeCaches()` and repaint; hover, hidden series
and the stacked legend's expanded state are untouched. `seriesColour (i)` is `chart[paletteIndices (n)[i]]` of the theme
in force, so it equals what the next paint draws.
**Cost if wrong.** None known; a subclass that forgets to clear a cache in `dropThemeCaches` keeps an old colour.

## R-C10: hidden series are remembered by name (Task 1.2)

**Decided.** The hidden set holds legend entry names, not indices, so a re-parse that inserts a series ahead of a hidden
one keeps the right one hidden. If new data would leave every entry hidden, the set is cleared, so at least one series
always shows (`useSeriesVisibility.ts`: the last visible series cannot hide).
**Cost if wrong.** Two series with the same name hide together.

## R-C11: series marks in the plain themes draw the reference look (Task 1.2)

**Decided.** A mark is "plain" when it is solid with a round marker, which is every light and dark mark. Plain marks draw
exactly as the reference: solid strokes, plain fills, a 10 x 10 rounded swatch. High contrast marks (`Tokens.seriesMarks`)
draw dashed strokes, marker shapes on points, a fill patterned with the marker in the panel colour and a dashed edge for
bars and slices, and a swatch of an 18 px dashed line with the marker on it. The same swatch is drawn in the row legend,
the stacked legend (Pie, Radial, SingleStackedBar) and the tooltip rows, so no slice or row is linked to its series by
colour alone (review round 1). The wider swatch can wrap the row legend into more rows; a theme switch that changes the
preferred height tells the parent (`invalidatePreferredSize`) so the legend is never clipped.
**Cost if wrong.** High contrast charts look busier than the others; that is the point (nothing told by colour alone).

## R-C12: a bar chart reads its data from the `series` prop; mounted Series parts are hidden placeholders (Task 1.3)

Decided: BarChart and HorizontalBarChart register `series` as a slot with `slotValuesForUpdates`, so the raw Series values stay in the props and `buildChartData` reads them as before. The Series components the reconciler mounts are hidden (height 0, draw nothing), as Col is to Table. A flat value domain (no series, or every value 0) shows 0 to 1 so the scale never divides by zero.
This departs from the brief's interface wording, which has the chart read the mounted Series parts. Reason: the props already carry the evaluated values, Series is data only, and reading the props keeps one source of truth for edits; a Series statement that lands later or is edited re-runs `update` on the same chart (tested). The next chart task should follow this, not the brief's wording.
Cost if wrong: if a later task needs Series to carry its own state (a per-series colour), the chart must read the mounted parts instead; the hook is `setSlotChildren`.

## R-C13: grouped bars share the band over the visible series; stacked rounding is on the outermost segment (Task 1.3)

Decided: the inner band scale is `scaleBand().range([0, bandwidth]).padding(0.05)` (BarSeries.tsx:63), which in d3 sets both the inner and the outer padding to 0.05, over the visible series, so hiding a series widens the others. The value scale covers the visible series only too (BarChart.tsx:106 hands useYScale the visible keys; useChartData.ts:30-33 filters hidden ones out), so hiding a series rescales the axis. A bar is at most 16 wide, centred in its slot. In a stack only the outermost non-zero segment of each sign rounds its far end; a grouped bar always rounds its far end. In HorizontalBar the group height and the value domain count the visible series only (useHorizontalBarChartOrchestrator.ts:175-180, 235-236, 249), so hiding one shrinks every row and shortens the scrollable content; the scroll offset is clamped to the new limit when it is read. Ruled again on 2026-12-13 (fix round 1 of Task 1.4), reversing the first version of this ruling ("the scale covers every series, rows stay put"), which the source does not support.
Cost if wrong: hiding a series would instead leave the axis and rows where they were; `ChartFrame::valueExtent` and the `bars` count in `HorizontalBarChart::rowsFor`.

## R-C14: the internal line runs along the bar's length, white at 0.3 (Task 1.3)

Decided: a 1 px line in the key ink (the theme token that is light in every theme, so it matches the reference's white at 0.3) at 0.3 alpha, centred across the bar, inset 6 from both ends, drawn when the length is at least 8 and the thickness at least 3 (so a vertical bar needs 3 wide and 8 high). The reference does not say which axis the line follows for horizontal bars; ours follows the length.
Cost if wrong: the line is drawn across instead of along; swap two arguments in `paintBars`.

## R-C15: HorizontalBar value axis and titles (Task 1.3)

Decided: the value axis is the fixed 40 px band under the body with `tickCountFor(width)` ticks formatted by `formatTick`, a 16 px inset at both ends, and dashed vertical grid lines (solid zero line when the domain spans negatives). The yLabel sits above the chart and the xLabel below the axis. The label row is 15 px (`frameLine`). Row geometry is the reference's (research 5.3): the row top is `topPad + i * groupHeight`, and a single row is not re-centred inside its 80 px floor (the floor only raises the content height, which centres the whole block).
Cost if wrong: tick density or title placement differs from the reference; contained in `HorizontalBarChart.cpp`.

## R-C16: HorizontalBar scrolls by the mouse wheel, one row per step (Task 1.3)

Decided: following research 5.3, the offset snaps to whole rows (targets `i * groupHeight`, the last clamped to `maxScroll`). A discrete wheel notch (`isSmooth` false) is exactly one row. Smooth (trackpad) deltas accumulate, and one row is stepped each time the accumulated delta reaches 0.5 wheel units, after which the count restarts; a change of direction restarts it too. A delta of 0 (a horizontal-only swipe) never scrolls and goes to the parent. Direction follows JUCE: with `isReversed` false a negative deltaY is the wheel pushed down and shows later rows. A step up from the clamped end (which is usually between two rows) lands on the row boundary above it, not two rows up. When nothing moves, the wheel goes to the parent. No scrollbar is drawn. A new, shorter data set clamps the offset, and so does hiding a series: the offset is clamped when it is read (`scrollOffset`), not when it is stored, so showing the series again gives back a valid position, the end it was scrolled to.
The 0.5 threshold is ours: the reference snaps by row but does not say how a smooth swipe is counted.
The chart consumes a wheel event when it can still scroll that way (something to scroll, a nonzero deltaY, not already at that end): sub-threshold smooth deltas are swallowed, not passed to the enclosing panel. Everything else is forwarded to the parent: a zero or sideways delta, a chart that fits, a step blocked at the top or bottom. The partial sum is cleared by new data (`update`), by a resize, and whenever an event is forwarded. Momentum (`isInertial`) events keep stepping, as native momentum scrolling does.
Cost if wrong: a swipe scrolls faster or slower than expected; one constant (`wheelThreshold`). A scrollbar can be added later without touching the geometry.

## R-C17: Line and Area stacking, gaps and domain (Task 1.4)

Decided: AreaChart is stacked (AreaChart.tsx:57) and stacks the visible series only (research 0.3): a series' top is its value plus the running total of the drawn series below it, with a missing value counting 0 in that total; a missing value in the series itself leaves no point, so its fill and edge split into runs. The y domain is the min and max of every running total over the visible series, with 0 included, so hiding a series rescales (AreaChart.tsx:128-134; useChartData.ts:30-33). The same holds for LineChart, which takes the extent of its visible series through the shared `ChartFrame::valueExtent`. A run of one point draws no area, only a dot (research 3.3); a lone line point draws a dot of radius 3. LineChart is never stacked. The fill's lower edge is the running total below (the zero line for the first drawn series) and follows the chart's curve, as d3.area does. The hover tooltip shows each series' own value, not the stacked total. The research text says the Line and Area wrappers take the same arguments, so `variant` is the curve (linear, natural, step), not a stacking switch.
Cost if wrong: an area that should overlap rather than stack changes `levelsFor`; one function.

## R-C18: area gradient box and the reference's unflipped gradient (Task 1.4)

Decided: the SVG gradient has no explicit units, so it spans the bounding box of the series' fill: 0.6 opacity at 5% of the box height fading to 0 at 95%, top to bottom (`ColourGradient::vertical`, juce_ColourGradient.h:111), one gradient per series over all its runs. The reference flips the gradient for an all-non-positive unstacked series; the area is always stacked here, so that case is not built. The edge line (2 px) carries the series' dash and, for any series whose mark is not plain (high contrast), a marker on every point, so the fill is never the only sign of a series.
Cost if wrong: gradient geometry differs slightly from the reference; contained in `paintPlot`.

## R-C17b: Area gaps, clip and hover dot follow AreaSeries.tsx (Task 1.4 fix round 1)

Decided: an area series is drawn as one unbroken stacked path through every row (a missing value adds 0, so the edge dips to the total below) and is clipped to the runs where it has values, each run padded 1 px for the stroke (AreaSeries.tsx:85-105, 213-233). Natural and linear clip to `[x(start), x(end)]` of each run of two or more present values; a lone present value draws a radius-3 dot and no band. Step extends each run to the midpoints between neighbouring rows (`x(start-1)/x(start)` and `x(end)/x(end+1)`, the row's own x at the ends), so a lone step point is a half-slot band either side and has no dot (:47-56). The gradient box is the bounds of the whole unbroken path, clipped rows included. The hovered point is an outer disc of radius 4 in the panel colour (`$foreground`) with a 1 px border stroke and an inner dot of radius 2 in the series colour (LineDotCrosshair.tsx:200-201, charts.css `active-dot-outer`).
Cost if wrong: gaps draw per-run curves instead of one clipped curve (visible only with monotoneX and step across a gap); `runsIn` and `fillsIn` in `LineCharts.cpp`.

## R-C19: where the source overrides the research notes for the round charts (Task 1.5)

Decided: the source wins on four points. (1) `radarLabelLayout.ts` is 97 lines, not the "141-217" the notes cite; the numbers used are read from the file (EDGE_MARGIN 4, MIN_RADAR_LABEL_BUDGET 12, padding `min(16, max(6, 0.15 * size - lineHeight))` at :55-57, `maxLines = |sin| >= 0.7 ? 1 : 2` at :83, the budgets at :85-96). (2) The brief says an all-zero pie total shows 0%. That is `formatPercentage`, which only the `format="percentage"` prop selects, and the wrappers never pass it. What the wrappers do show is the stacked legend's `formatStackedValue`: `"0.0%"` for a total of 0 or less, `"No data"` for a missing value, else one decimal; the tooltip row shows the number itself. (3) SegmentedBar colours by input order (`ramp[index % ramp.length]`, SegmentedBar.tsx:65-68), not through the distributed palette every other chart uses (`ChartFrame::paletteInOrder`). (4) The single bar's legend does not hide entries (SegmentedBar.tsx:28-29, hover only), so its clicks do nothing (`ChartFrame::legendToggles`).
Cost if wrong: a figure differs from the notes' by the lines above; each is one constant or flag.

## R-C20: the slice charts take plain arrays, so they have no slot (Task 1.5)

Decided: the vendored schema types `labels` as strings and `values` as numbers for PieChart, RadialChart and SingleStackedBarChart, so a `Slice` placed in `labels` is dropped by the argument check. These charts therefore register with no slot and read `labels` and `values`; a value that is not a number is 0 (genui-lib/Charts/PieChart.ts). `Slice(category, value)` is registered as a data-only part (no height, no slot), as `Series` is. The legacy reading is kept in `SliceFrame::readRows`: when `values` is empty and `labels` holds Slice elements, each is a row, and a Slice whose value is not a number is "missing" (No data; no wedge, bar or segment). It is reachable only from a host that skips the schema check; the tests cover it with direct props. A `Slice` is still a legal child of a Stack, where it renders nothing in the reference and here (`Slice.ts` is `component: () => null`); the gallery sample places one only so that the component counts toward the sweep. The legacy rows follow `buildSliceData` (helpers.ts:64-69): no filter on the category's type (a number is a label by `toString`), and `toChartNumber` on the value.
Cost if wrong: a library that accepts Slice in `labels` would need the slot back (`standardComponent("PieChart", { "labels" }, ...)` and `slotValuesForUpdates`, as RadarChart does for `series`).

## R-C21: sizing, centring and percentages for the slice charts (Task 1.5)

Decided: the chart rectangle is the base's chart rect (a pie or radial chart beside its stacked legend gets `(width - 20) / 2` at widths of 400 and over, the whole width below); `availW` is its width and `availH` its height (296 by default). The size is `max(150, min(500, availW, availH))`, and for a half circle `min(500, availW, 2 * availH)` (useCategoricalChartOrchestrator.ts:90-93). The svg box (size wide; size tall, or size / 2 + 10 for a half circle) is centred in the chart rectangle both ways; the half circle's centre is 10 px above the svg's bottom (:95-98). Percentages are taken over the visible, non-missing rows (StackedLegendView.tsx:92-96), so hiding a row re-spreads the others and a hidden row still shows its share of what is visible. The angle clamps a negative value to 0, as d3's pie does (`v > 0 ? v * k : 0`: no negative arc is drawn, and it is left out of the angle sum), and the single bar's `max(0, v)` (segmentedBarGeometry.ts:14-28) does the same. The pie's and radial chart's stacked legend does not clamp: its total sums the raw values and each row is `value / total` (StackedLegendView.tsx:95-97; stackedLegendLayout.ts:28), so a negative value shows a negative share (`[3, -1]` reads 150.0% and -50.0%). The single bar's legend is the share of its segment, so it stays clamped. Empty data: the genui-lib wrappers return null (Pie shows a skeleton while loading); we draw the base's "No data available" empty state, which the plan's empty-state rule asks for.
Cost if wrong: a chart sits a few pixels off the reference's position; `geometryIn` in each class.

## R-C22: pie details (Task 1.5, hover brightness added in fix round 1)

Decided: a pie's wedges run clockwise from 12 o'clock, largest first, ties in written order (a stable sort of `Number(v) || 0`, polarUtils.ts:10-16). The donut band is 0.9 to 1.0 of the outer radius, the hole 0.28 of the band's inner radius, the pad angle 0.5 degrees with `padRadius` the outer radius (PieChart.tsx:23-27, 98-99). The donut's track runs from the hole to the band's inner radius, and the whole slice from the hole out is the hit area, so the pointer is caught over the track too. A hovered wedge lifts 8 px along its bisector (none for a full circle) and every other wedge drops to 0.4 opacity (PieSlices.tsx:12, 22-25; polarUtils.ts:18-29); the hit area is the un-lifted base shape, so the wedge does not flicker under the pointer. The hovered wedge, and a hovered radial bar, are also brightened by 8 percent (`filter: brightness(1.08)`, polarUtils.ts:18-29): the theme's series colour at 1.08 times its HSB brightness, clamped at 1, worked out at paint time (`frameBrightened`, `fillSeries`' `brightness`), so no second colour per theme is stored. `withMultipliedBrightness` matches CSS's per-channel scaling only while the brightest channel times 1.08 stays within 255 (a channel of at most about 236); a brighter colour brightens less than in CSS, and one already at full brightness not at all. A dark-palette hover test checks the colours in the matching range. `fillSeries` skips the scaling at brightness 1, so Bar, Line, Area and HorizontalBar fills are exactly the palette colour. On a donut the track and the band lift together and both brighten (PieSlices.tsx:198-212 puts both in the translated group).
Cost if wrong: the hovered wedge differs by a few levels per channel; `frameHoverBrightness`.

## R-C23: radial chart details (Task 1.5)

Decided: the largest bar is at 0.45 of the size and the hole is 0.25 of that (RadialChart.tsx:86-87); each bar is `(max - min) / n` thick over the visible rows, starts 2 px above its ring's inner edge (BAR_GAP, :19), and has rounded ends of radius 10 (:51). Its sweep is its value over the largest visible value, a full turn for the largest (RadialBars.tsx). The wrappers pass no `variant`, so the half-circle form is not built. The grid is off by default and is not built. The bar's own shape is the hit area. A hovered bar is brightened by 1.08 as a pie wedge is (R-C22).
Cost if wrong: a library that passes `variant` or `grid` needs those two reads added to `RadialChart`.

## R-C24: single stacked bar details (Task 1.5, rebuilt in fix round 1)

Decided: the geometry is the compiled stylesheet's, `node_modules/@openuidev/react-ui/dist/components/Charts/SegmentedBar/segmentedBar.css` (one minified line, line 1; the rule names below locate each value). `.openui-segmented-bar` is `height: 20px` with `padding: var(--openui-space-2xs)` (4 px) and `gap: var(--openui-space-3xs)` (2 px), so the segments are 12 px tall and share the width the padding and the gaps leave. The segments are flex children whose widths total 100% of the content box, so each shrinks in proportion to its basis: a segment is `max(0, v) / total` of `(width - 8 - (n - 1) * 2)`, `n` counting only the segments that have data (a missing one is not rendered, SegmentedBar.tsx:183, so it has no gap either). `.openui-segmented-bar-segment` has `min-width: 2px`, applied to every segment. Each segment's inline `width` is its percentage, so CSS flex shrinks them in proportion to their basis and freezes any that would go under 2 px at 2 px, sharing the free space again among the rest until none is left to freeze (css-flexbox-1 9.7); `rndFlexWidths` does the same, so the other segments absorb the pixels a clamped one takes (a 1 and a 999 over 592 px are 2 and 588, not 2 and 589.41). `.openui-segmented-bar` is `overflow: hidden`, so a row whose 2 px minimums alone do not fit is cut at the track (the paint clips to the track). `.openui-segmented-bar-segment-line` is a 1 px line across each segment's middle, 5 px in from each side (`left: 5px; width: calc(100% - 10px)`, at least 2 px, clipped to the segment), snapped to a pixel row. The first and last segment have radius-xs on their outer corners (`:first-child`, `:last-child`). The reference's `box-shadow: var(--openui-shadow-s)` on the track and the segments is not drawn in this track: shadow-s on track and segments is drawn with the shared helper at Merge 3 (the cards track builds the one shared shadow helper, with per-theme strength from the reference `--openui-shadow-s` and `--openui-shadow-m` tokens, and charts adopt it). The tooltip rows are "Value" (the number, or No data) and "Percentage" (`toFixed(1)` and a percent sign, or a dash for a missing one), anchored at the segment's top centre with placement "top", offset 20, flipping below when there is no room (SegmentedBar.tsx:35-45, 283-302; `ChartFrame::tooltipAnchor`). The default legend has a Separator above it (:305-317): a 1 px rule with the container's 12 px gap (`--gap`, space-m) each side, so the legend starts 25 px below the bar (`ChartFrame::legendSeparator`). Others dim to 0.5 on hover (:195). The legend is the row legend with the percentage after each name (DefaultLegend.tsx:124-133).
Cost if wrong: a pixel or two of position; every number is a constant in `SingleStackedBarChart`.

## R-C25: the radar chart, and colours the reference has no token for (Task 1.5)

Decided: size `max(150, min(500, availW, availH))`, radius 0.35 of it, five rings at `(i + 1) / 5` of the radius, axis `i` at `2 pi i / n - pi / 2`, the scale from 0 to the largest visible value (1 when that is 0), not niced (useRadarChartOrchestrator.ts:85-111; RadarGrid.tsx:19). The outline is the whole polygon when nothing is missing and otherwise a polyline per run of present values, each run starting just after a missing axis; a run of one is a dot of radius 4 (RadarSeries.tsx; polarUtils.ts:48-66). The fill is 0 opacity in the reference's default `line` variant, so none is drawn. Hover picks the axis nearest the pointer's angle, anywhere in the chart (RadarChart.tsx:60-66), and marks every visible series at that axis. Labels: the container is at least the size wide, measured from the chart's left edge; a label with under 12 px of room is not drawn; one that has 2 lines of room wraps at spaces (a word wider than the room is cut by letter) and its last line ends in an ellipsis when text is left. The `height` prop is honoured by `applyCartesianProps` although the radar wrapper does not pass one. Colours and radii (the theme has no token named like the reference's, so each is the nearest one, chosen once here): the donut track is `--openui-sunk` (4 percent ink), which has no token, so it uses `ground`, the nearer of the two (`hairline` is a much stronger line); the single bar's track is `--openui-background`, which is `ground`; the line across a segment is `--openui-border-accent-emphasis`, the accent blue (oklch 0.546 0.215 262.881) at alpha 0.3 in the light tokens and 0.4 in the dark ones, so it is the theme's link-family blue, `link`, at that alpha (`lineAlphaLight`, `lineAlphaDark`; dark is told from light by the ink being brighter than the panel); the orange `accent` is never used, being for live state only; the separator is `--openui-border-default`, `hairline`; the radar rings and spokes are `--openui-border-interactive`, and `Theme.h` has no interactive-border token, so they use `border`, the nearest; `--openui-foreground` is the surface colour (the tooltip background), which the project maps to `panel`: the active radar dot (`.openui-radar-chart-active-dot-outer`) is a `panel` disc with a 1 px `border` ring (`--openui-border-default`), and the vertex and lone-axis dots (`.openui-radar-chart-dot`) have a 1.5 px `panel` stroke. The single bar's `radius-s` track is `radiusMedium` (3 px) and its `radius-xs` segment corners are `radiusSmall` (2 px), the two smallest radii the theme has.
Cost if wrong: a track, rule or ring reads lighter or darker than the reference; one token each in `paintPlot`.

## R-C26: the scatter chart (Task 1.6)

Decided: `ScatterChart(datasets, xLabel?, yLabel?)` reads `ScatterSeries(name, points)` and `Point(x, y, z?)` from the raw slot values, as `Series` and `Slice` are read (R-C20): `ScatterSeries` and `Point` are data-only parts registered with no slots, so the chart takes the points from the `ScatterSeries` value props and the parts themselves render nothing. A point is kept only when both x and y coerce to a number (genui-lib/Charts/ScatterChart.ts); `z` is read by the schema and never used. The domain is the extent of every point of every dataset, hidden or not (useScatterChartOrchestrator.ts:111-132), so hiding a dataset from the legend does not move the others; with no point at all it is 0 to 100 on both axes, and both scales are niced with no forced zero. The inner height is the chart height less the 10 px top trim and `X_AXIS_HEIGHT` 28 (`:143-150`), the y axis is as wide as its widest tick plus 10, x ticks run at `max(2, floor(width / 60))` (NumericXAxis, MIN_TICK_SPACING 60), and the grid is dashed `3 3` with a solid zero line only when the y domain spans a negative. Dots are radius 4, 1.5 px panel ring, 1.5 times that radius when hovered, and every dataset but the hovered one's drops to 0.3 while a dot is hovered (ScatterDots.tsx:20-75); hover takes the nearest visible dot within 30 px (SNAP_RADIUS, `:164-197`) and only inside the plot rectangle. The tooltip title is the dataset name and its two rows are `{xLabel ?? "X", x}` and `{yLabel ?? "Y", y}` in the dataset colour (`:240-250`). The legend has one entry per dataset and the last visible dataset cannot be hidden (useSeriesVisibility). Empty state: the wrapper returns null for no datasets and the schema has no `height`, so ours draws the base's "No data available" (plan rule) and the height stays 296.
Cost if wrong: a domain or snap distance off by a few pixels; the constants are in `ScatterChart`.

## R-C27: where the reference's axis legend is not copied (Task 1.6)

Decided: the reference draws the axis titles of a scatter chart as an "X-Axis:" and "Y-Axis:" legend strip; ours follow R-C7 (the y title above the plot, the x title below), as the other cartesian charts do, so one rule covers every chart. An `xLabel` of `""` stays `""` in the reference (`??`); ours treats only a value that is not a string as missing, so `""` reads as the empty title and shows nothing, the same outcome without a special case. The scatter chart is not `compactInCompositeBody`: it stays 296 high in a composite card, as the library's only compact charts are the ones the cards track already lists.
Cost if wrong: the titles sit in a different place from the reference; `paintPlot` in `Scatter.cpp`.

## R-C28: the long-label and streaming checks found one slow path (Task 1.6)

Decided: `ChartStreamingTests.cpp` streams every chart sample one character at a time and compares the picture with a one-shot render, and puts 200 character labels and values of 1e15 into every chart at 320 px. The one real defect it found was in the radar chart's label wrapper: a single word of 200 characters was cut by trying every shorter prefix in turn, 190 text measurements per line, and a 200 character label took over a second. `rndWrap` now finds the longest prefix that fits by binary search (the width only grows with length), which gives the same cut in about 8 measurements; the test's one second budget is the guard. The streaming test needed no change to any chart.
Cost if wrong: none to the output; `rndWrap` in `RoundCharts.cpp`.

## R-C29: the single bar's layout is found once (Task 1.6, carried from Task 1.5's review)

Decided: `SingleStackedBarChart::segmentBounds` ran the flex freeze loop on every call, and paint, hit testing, the tooltip and the line all call it per segment. The boxes of all segments are now found once per layout and kept (`segmentLayout`), keyed by the track width and the visible total, and dropped by new data (`update`), a size change (`resized`) and a theme change (`dropThemeCaches`). A test counts the layouts (`layoutRuns`): five rounds of paint, hover and tooltip find none, a new width one, a theme change one. The clip test for the track was vacuous because it painted with `paintEntireComponent`, which clips to the component's own bounds, and probed outside them; it now calls `paint` into an image wider than the track and fails with the clip removed. High contrast tests were added for the segment line and the radar rings.
Cost if wrong: a stale segment position after a state the key does not see; the key is width and total, plus the three drops.

## R-C30 Scatter fix round (task 1.6, MOO-949)

- The scatter axes are worked out once per paint and once per hit test (`dotCentreIn` takes the geometry). Before, every dot rebuilt the layout, the domain and the tick measures, so a paint cost N builds.
- Hover is kept as (dataset, point) across an update: the flat index the base keeps moves when an earlier dataset gains or loses a point, so `update` puts the hover back on the same dot, or drops it when that dot is gone (`ChartFrame::setHoverTarget`).
- Dimming is per dot, as ScatterDots.tsx:46 and :62-65 set fill-opacity and stroke-opacity on each circle: dots that overlap still stack. A transparency layer per dot does the same.
- Spec 8.4 (language.md:544): a component slot accepts any component, so `Point` in `ScatterChart` or `ScatterSeries` in `Point` list passes the validator with no diagnostic. The chart leaves out an element that is not a `ScatterSeries` (datasets) or a `Point` (points). Data (a number, string) in the slot is a `type-mismatch` from the validator and is left out. The shared validator is unchanged.
- The long-label test compares each chart with long labels to the same chart with short labels (25x plus 100 ms), not wall-clock. With the old linear word cut it fails: radar 2257 ms against 10.8 ms.
- `rndWrap` is declared in RoundCharts.h so a test can pin the cut index.

## R-C31 Scatter dimming without layers (task 1.6, fix round 2, MOO-949)

R-C30 dimmed with one transparency layer per dot; in JUCE a layer is an offscreen image the size of the clip, so a hovered paint cost N clip areas. The 0.3 is now multiplied into the marker's fill and ring colours (`drawMarker` takes an `alpha`), which is what ScatterDots.tsx:46 and :63-64 do with fill-opacity and stroke-opacity. Overlapping dimmed dots still stack. Hover stays keyed by dataset index (the reference keys by name); that goes to the whole-branch review.

## R-C32 Cheap lookups, alpha instead of layers, cached layout (pre-merge round A, MOO-949)

- Legend lookups: `ChartFrame::legendCount()` and `legendName (i)` answer "how many entries, and what is entry i" without building the legend. `isHidden`, `paletteSlot`, `toggleSeries` and the height rules use them, so a paint builds the legend a few times, not once per mark. `SliceFrame` answers from its rows. The palette index of one entry comes from `paletteIndexAt (i, n)`, which builds no list; `paletteIndices` is written through it. `SliceFrame` finds its two totals once per legend.
- Alpha through the colour: `fillSeries`, `strokeSeries`, `paintSwatch`, the legend text and the slice track take an `alpha` that multiplies every colour they draw. A dimmed pie slice, radial bar, single-bar segment or faded legend entry is drawn with its alpha and opens no transparency layer (an offscreen image the size of the clip). Marks of these charts never overlap, so the result equals the layer's. In high contrast the panel-coloured marker tiles and dash are drawn at the same alpha, so the pattern dims with its mark. (Corrected in R-C33: a pattern drawn at alpha over a fill already at alpha keeps alpha squared of its contrast; a layer keeps alpha, so high contrast uses one.)
- Layout cache: `layoutFor (width)` returns a reference to a layout kept per width and dropped when the data, the hidden set, a title, the height rules, the look and feel or the parent changes. A mouse move costs one layout, not two. `paint` takes a copy because `paintPlot` may ask for another width.
- Scatter hover is keyed by dataset name, as `isHoveredDataset` compares names: `update` puts the hover back on the first dataset of that name, and a same-named dataset is not dimmed. This replaces the dataset-index rule of R-C31.
- The base owns `visibleSeries`, `setSlotChildren` (one data-part list, hidden) and `paintGridLine` (dashed 3 on 3, or solid for the zero line); the four chart-local copies are gone.

## R-C33 Composite height in the footer, resting shadows on the single bar, high-contrast dimming, hover by index (pre-merge round B, MOO-949)

- Composite height: Area, Bar and Line take 180 in a composite card's body and footer (react-ui `CompositeCardBlock/index.tsx:33` sets COMPOSITE_CARD_CHART_HEIGHT, `:59-62` applies it with no location check). The constant is `ChartFrame::compositeHeight`. HorizontalBar keeps its own height in both slots.
- Resting shadows: the single bar's track and each segment carry `--openui-shadow-s` (segmentedBar.css), through `paintRestingShadow`. The track's shadow is drawn before its fill; the segments' shadows are drawn inside the track's clip (overflow: hidden) from two combined paths (full strength, and dimmed with the shadow scaled by the segment's opacity). A paint runs 4 blurs (two layers for the track, two for the solid segments) and a hovered paint 6 (two more for the dimmed segments), each over the track's width, however many segments there are. Only the segment outlines and their shrunk shadow outlines are cached with the layout (dropped with the theme and the data), not the blurred images. High contrast draws none (`shadowScale` 0). The segments' shadow reaches into the 2 px gap, as the reference's does. The dark set (display at 0.06 to 0.10 over the panel) is under one colour level, so the tests measure it in light only. `Tokens::dark` replaces the local brightness guess.
- High-contrast dimming (N-1): a dimmed patterned mark (pie wedge, radial bar, single-bar segment, faded marked legend swatch) shares one transparency layer per paint in high contrast only. The pattern is drawn over its own fill; both at alpha leave alpha squared of the pattern's contrast (0.16 at 0.4), a layer leaves alpha (0.4). Light and dark open no layer, so R-C32's alpha-through-colour holds there. Measured: 93 against 579 plain without the layer.
- Scatter hover (N-2): `update` keeps the hover on the same dataset index when that index still holds a dataset of the same name and the dot exists. When the dataset is still there but the dot is gone, the hover is dropped. Only when that index no longer holds the name does the first-of-that-name lookup run. Names can repeat or be empty.
- Cost counters (N-3): `SliceFrame::totalsBuilds()` counts the visible-totals sums; a paint, a hover and a legend cost a few, never one per slice.
- Gap baseline (pre-merge round C): the pixel in the 2 px gap between two single-bar segments, light theme, reads a Manhattan RGB distance of 9 from the track ground (JUCE `DropShadow`, two layers each side). The reviewer's Gaussian estimate of the reference is about 7. The gap test's bound is 12 (it was 6, then 24); a later change of shadow strength should move this baseline, not the bound.
- High-contrast layers (B-1, B-2): the legend's faded marked swatches share one layer per paint, clipped to their bounding box (not the chart), opened after the entries. Tests: `highContrastLayersPerPaint` (exactly 1 layer in high contrast, 0 in light and dark, for Pie, Radial, single bar and the legend with 9 hidden entries; every hover asserted to land) and `highContrastDimmedPatternKeepsContrastEverywhere` (pixel contrast for Radial, single bar and the legend swatch against the layer's result, worst error 6 of 12 allowed).
