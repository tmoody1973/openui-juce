# Milestone 5 reference behaviour (charts, Markdown, DatePicker, metric indicators, card blocks, theme tokens)

Research input for the Milestone 5 plan. Every claim cites `file:line` relative to
`packages/react-ui/src/` of `@openuidev/react-ui@0.20.3` unless a section says otherwise.
Where I did not read a source, or could not determine a fact, the text says
"not determined" and names what I looked at. Nothing here is a guess.

## 0. Provenance

- Repo https://github.com/thesysdev/openui, tag `@openuidev/react-ui@0.20.3`, commit
  f44b643b9fdbe3fa0a725a97e5f0012ebb9d5f1d (same pin as `m4-reference-behaviour.md`).
- TSX read from `tools/export-library/node_modules/@openuidev/react-ui/src/` (published
  package, no `.scss` there). SCSS read from the M4 shallow clone of the same tag (scratchpad
  `m4ref/up/packages/react-ui/src/`). Theme objects read from
  `@openuidev/react-components/dist/components/ThemeProvider/defaultTheme.mjs` (react-ui's
  `components/ThemeProvider/defaultTheme.ts:1` just re-exports it).
- The 82-component set still stands (PR #1385 not merged, per M4).
- Spacing and typography tokens that M4 section 0.1 already recorded are repeated in section
  Theme tokens only where Milestone 5 needs them.
- Not read at all: `library.json`, the docs `.mdx` examples (`docs/content/docs/openui-lang/*.mdx`),
  `prompt-options/`. So there are no "Examples" sub-sections below; argument lists come from
  the zod schemas in `genui-lib/*/schema.ts`.
- Not read: `CodeBlock` internals (syntax highlighter theme colours), `CondensedXAxis` and
  x-label truncation, `HorizontalBarChartImpl.tsx`, `useHorizontalBarChartOrchestrator.ts`,
  `horizontalBarGeometry.ts`, `radarLabelLayout.ts`, `Calendar` scss, `cssUtils.scss` mixin
  bodies (`typography(number, ...)`), react-day-picker keyboard handling.

## 0.1 Chart architecture (applies to every chart section)

- Charts are NOT Recharts. They are hand-written SVG on d3-scale and d3-shape, with a spring
  animation engine (`components/Charts/shared/core/spring`, imported at
  `Charts/RadarChart/parts/RadarSeries.tsx:3`).
- The genui wrappers call the chart components with `isAnimationActive: false`
  (`genui-lib/Charts/BarChartCondensed.ts`, `RadarChart.ts`, `PieChart.ts`, etc.). Entrance
  keyframes exist in CSS but never run under OpenUI Lang. SingleStackedBar passes nothing, and
  `SegmentedBar` defaults `isAnimationActive = false` (`Charts/SegmentedBar/SegmentedBar.tsx:38`).
  Hover transitions (spring follow of tooltip/crosshair/active dots) still run.
- Wrapper (cartesian) charts render the "condensed" variants: `BarChartCondensed = <BarChart
  condensed/>`. Condensed means fit layout (all categories squeezed into the width, no scroll),
  `tickVariant` default `singleLine`, `legend`, `grid`, `showYAxis` default true; `crosshair` and
  `highlight` default false; `activeDots` default true for Line and Area.
- Height: `height` prop, else container height, else `DEFAULT_CHART_HEIGHT = 296`
  (`Charts/utils/constants.ts:18`). `CHART_MARGIN_TOP = 10` (`:13`). `MIN_TICK_SPACING = 40`.
- Empty state: text "No data available", body default, `$text-neutral-secondary`, min-height 200
  (`Charts/chartBase.scss:95-105`). A wrapper returns null (renders nothing) when required props
  are missing or the shaped data is empty (see each section).
- Shared data helper `buildChartData` (`genui-lib/Charts/dataSchemas.ts`, `genui-lib/helpers.ts`):
  with `labels` plus `Series` elements, one row per label `{category: label, [series.category]: values[i]}`;
  a key is set only when `i < values.length`, so a short `values` array leaves the key missing
  (rendered as missing, see below). Tabular fallback: if `series[0]` is an array, column 0 is the
  category and `labels.slice(1)` are the series names. `asArray` wraps a scalar and maps null to [].
- Virtual components (render null, only carry data): `Series {category: string, values:
  (number|null)[]}`, `Slice {category, value}`, `Point {x, y, z?}`, `ScatterSeries {name, points: Point[]}`.
  `null` in `values` means a missing value.
- Value coercion: `toChartNumber` (`Charts/utils/chartValue.ts`) returns null for non-finite,
  empty string and non-numeric; booleans become 0/1. Missing value tooltip text is
  "No data" (`MISSING_VALUE_LABEL`, `chartValue.ts:19`).

### 0.2 Palette and series colours

- Fallback palette OCEAN_DEFAULT, 11 stops, light to dark blue (`Charts/utils/paletteUtils.ts:15-27`):
  `#0D47A1 #1565C0 #1976D2 #1E88E5 #2196F3 #42A5F5 #64B5F6 #90CAF9 #BBDEFB #E3F2FD #EFF8FF`.
- Priority (`paletteUtils.ts:107-116`): `customPalette` prop, then `theme[paletteName]`, then
  `theme.defaultChartPalette`, then OCEAN_DEFAULT. Palette names used: `barChartPalette`,
  `lineChartPalette`, `areaChartPalette`, `pieChartPalette`, `radialChartPalette`,
  `radarChartPalette` (`RadarChart.tsx:44`), `defaultChartPalette`; `SegmentedBar` uses
  `barChartPalette` (`SegmentedBar.tsx:67-70`). The built-in light and dark themes define NONE of
  these (grep for "Palette" in `defaultTheme.mjs` only hits two doc comments), so under defaults
  every chart uses OCEAN_DEFAULT.
- Distribution (`paletteUtils.ts:68-96`): n=1 uses the middle colour (index 5, `#42A5F5`); n=2 uses
  `[mid-1, mid+1]` clamped (indices 4 and 6: `#2196F3`, `#64B5F6`); n>=3 uses
  `wrap(mid + (i - floor((n-1)/2)))` where `mid = floor(len/2) = 5` and wrap is modulo palette length.
- Colour by series index in first-seen key order (`dataUtils.ts:20-30`). Pie and Radial colour by
  index in the value-DESCENDING sorted order (section PieChart). SegmentedBar colours by INPUT
  index, `ramp[index % ramp.length]` (`SegmentedBar.tsx:88`); it uses the raw palette, not the
  distributed one.
- Scatter: one colour per dataset via `useChartPalette` (`useScatterChartOrchestrator.ts:86-98`),
  distributed the same way.

### 0.3 Axes, grid, number formatting

- Y scale: `scaleLinear().domain(computeYDomain).range([innerH, 0]).nice()`
  (`hooks/cartesian/useYScale.ts`). Domain always includes 0: `[min(0,dataMin), max(0,dataMax)]`
  (`utils/yDomain.ts`). Stacked bars sum positives upward and negatives downward per row; area
  with `stackOffset "none"` uses running totals over the drawn series only. Values via `Number(v) || 0`.
- Tick count: `resolveTickCount(h) = max(2, floor(h / 40))` (`utils/constants.ts:36-39`), used by
  both Grid and YAxis; ticks are `scale.ticks(count)` (`shared/cartesian/axes/YAxis.tsx`).
- Y labels: x = width - 8, text-anchor end, middle baseline. Y axis width: measured from the
  widest formatted tick, min 20, max 200, padding 10; default 40 (`utils/styleUtils.ts`
  `measureYAxisWidth`, `hooks/.../useYAxisWidth.ts:9`).
- Tick number format `numberTickFormatter` (`utils/styleUtils.ts:1-21`): abs >= 1e3 gives suffix
  K, >= 1e6 M, >= 1e9 B, >= 1e12 T; one decimal when the scaled value is below 10, none at or
  above 10; a non-integer below 1000 uses `toFixed(2)`.
- Grid (`shared/cartesian/Grid.tsx`, `chartBase.scss`): horizontal dashed lines `stroke-dasharray
  "3 3"`, colour `$border-default`; the zero line is drawn solid only when the domain spans
  negatives. Tick text is label extra-small (12px/1.25) in `$text-neutral-secondary`.
- Scatter numeric axes: x `scaleLinear().domain([xMin,xMax]).nice()`, ticks
  `max(2, floor(chartWidth/40))` (`shared/cartesian/axes/NumericXAxis.tsx:30-31`).
- Axis titles in fit mode (what the wrappers use): `yAxisLabel` is a div top-left above the plot,
  `xAxisLabel` a div bottom-centre, both label extra-small `$text-neutral-secondary`; y label has
  `padding-bottom $space-s` (`shared/cartesian/layouts/CartesianChartLayout.tsx`, `chartBase.scss:112-122`).
  Scroll mode (not used by wrappers) moves them into the legend as "X-Axis: {label}" and "Y-Axis: {label}".

### 0.4 Tooltip (shared by all charts)

- `Charts/shared/core/PortalTooltip/ChartTooltip.tsx`: floating-ui, placement `right-start`
  (SingleStackedBar overrides to `top`, `SegmentedBar.tsx:224`), offset 20, flip, shift padding 8;
  rendered into `document.body` through a portal. Opacity fades in 0.12s with a spring-follow
  of the cursor. More than 10 items shows only the first 5 plus "Click to view all {n-5}"; two or
  fewer items stack name over value.
- `portalTooltip.scss`: min-width 128, max-width 240, padding `$space-xs` (6), radius `$radius-l`
  (10), 1px `$border-default`, background `$foreground`, `$shadow-s`, label extra-small text; colour
  dot 10x10; line indicator 4px wide.
- Payload (`hooks/core/useTooltipPayload.ts`): label is the category; one item per VISIBLE series
  with `toChartNumber(v) ?? "No data"`.
- Value formatter `tooltipNumberFormatter` (`shared/core/PortalTooltip/utils/index.ts`): below
  100000 uses `toLocaleString()` (negatives get "-"), otherwise K/M/B/T with `floor(x*10)/10`.

### 0.5 Legends

- `DefaultLegend` (`shared/core/DefaultLegend/DefaultLegend.tsx`, `defaultLegend.scss`): row of
  swatch + label; swatch 10x10 radius `$radius-2xs`; gap `$space-xs`; row gap `$space-m`; label
  extra-small. Clicking an entry toggles that series (hidden entries drawn at opacity 0.3). Show
  more / show less button when entries overflow. Percentage text shown only if `item.percentage`
  is defined; a missing entry shows "No data".
- `useSeriesVisibility.ts:17-18`: the last visible series cannot be hidden.
- `StackedLegend` (`shared/core/StackedLegend/*`, `stackedLegend.scss`): row height 32, padding
  4x8, radius `$radius-m`, hover background `$sunk`, swatch 10x10 radius 2.
  `LEGEND_ITEM_LIMIT = 6`, `SHOW_MORE_BREAKPOINT = 450`. At width < 450 or more than 6 items it
  shows "Show more" / "Show less"; otherwise a scrollable list with up/down buttons and a header
  "{n} labels" when it overflows. Click toggles a row; hovering a row highlights the matching
  slice. Value text: `"${value}"` for number format, `pct.toFixed(1)%` for percentage; missing
  shows "No data". Percentage is over the visible total.
- `ChartWithStackedLegend` (`stackedLegend.scss:155-182`): flex, gap 20px, centred. Row layout
  (chart and legend each 50% width, min-height 296px) from container width >= 400; column below.

## 1. BarChart

Wrapper `genui-lib/Charts/BarChartCondensed.ts` (exposed name `BarChart`).

1. Arguments: `labels: string[]`, `series: Series[]`, `variant?: "grouped" | "stacked"`
   (default grouped), `xLabel?`, `yLabel?`, `height?: number`. Null render when `labels` or
   `series` is absent, or `buildChartData` yields no rows. Passes `categoryKey: "category"`,
   `isAnimationActive: false`.
2. Component defaults (`Charts/BarChart/BarChart.tsx`): `barRadius` 4, `variant` grouped,
   `internalLine` true (wrapper does not override, so on).
3. X scale: band, `paddingInner 0.2`, `paddingOuter 0.1` (`hooks/cartesian/useXBandScale.ts:7-9`).
4. Grouped (`BarChart/parts/BarSeries.tsx`): inner `scaleBand` padding 0.05 across series; bar
   width capped at `DEFAULT_MAX_BAR_WIDTH = 16` and centred in its slot. Missing value becomes 0
   (`Number(v)||0`), so a zero-height bar. Negative bars grow downward from `yScale(0)`.
5. Stacked: one bar per band, width capped at 16; only the outermost segment in each sign
   direction gets the rounded outer corners (radius 4); interior joins are square.
6. Internal line: 1px, `rgba(255,255,255,0.3)`, inset 6px top and bottom, drawn only when the
   bar is at least 8 high and 3 wide.
7. Interaction: hover finds the band (`findBandIndex`) and draws a hover-highlight rect (fill
   `$text-neutral-primary`, opacity 0.04) over the band; tooltip lists all visible series at that
   category. Legend click toggles series (never the last). Scale is computed from ALL series so
   toggling does not rescale.
8. Entrance (disabled in OpenUI): `bar-grow` 0.6s ease-out, stagger `i*30ms`.
9. X tick label truncation/rotation: see 1.1. Not determined: bar click action wiring in OpenUI (wrapper
   passes no `onClick`).

### 1.1 Condensed x-axis label layout (Bar, Line, Area)

`Charts/shared/cartesian/axes/CondensedXAxis.tsx:39-137` draws, `Charts/utils/xAxisLabelLayout.ts:148-246`
decides. Constants: `X_AXIS_TOP_GAP 4` (plot bottom to label top), `X_AXIS_LABEL_PADDING 13`,
`MIN_X_AXIS_HEIGHT 30`, `LABEL_GAP 8`, `MIN_LABEL_WIDTH 40`, `ANGLED_LABEL_ROTATION -45`,
`MAX_X_AXIS_HEIGHT_SHARE 0.5` (label band at most half the drawable height).
1. Single-line band height `max(lineHeight + 13, 30)`; `lineCap = min(MAX_LABEL_LINES,
   floor((cap - 13)/lineHeight))` (`MAX_LABEL_LINES` lives in `labelWrap`, not read).
2. Angled variant, when the widest label `> slotWidth - 8`: rotate -45 degrees, anchor end, labels
   thinned to every `ceil(lineHeight / sin45 / slotWidth)`-th; band height `ceil((widest + lineHeight)
   * sin45) + 4`, clamped to `[singleLine, cap]`; kept text width `(height - 4)/sin45 - lineHeight`
   (`:218-228`). Near the axis start a rotated label is also cut to `(cx + yAxisWidth)/cos(angle)`.
3. Horizontal (non-angled): `interval = min(n, max(1, ceil((min(widest, 40) + 8) / slotWidth)))`,
   `labelWidth = slotWidth*interval - 8` (`:230-236`): so a label always gets at least min(its
   width, 40) px and only every n-th label is drawn when categories are narrower than that.
4. multiLine variant wraps each drawn label to `labelWidth` up to `lineCap` lines (band height
   `lines*lineHeight + 13`, min 30); otherwise one line, truncated with an ellipsis `...` (a real
   "…" glyph) by `truncateToWidth`. The full text appears in a hover tooltip only when truncated.
5. Horizontal labels are clamped inside the plot: box `[max(0, cx - w/2), min(chartWidth, cx + w/2)]`,
   text centred and shifted so it stays inside the box (`:100-111`). Text is anchored middle,
   `dominant-baseline: hanging`, at `y = 4`.
6. Scrolling layout (not condensed): categories widen up to `min(3*slotWidth, visibleWidth/2)` so
   labels show in full, plus an 8 px gap when that does not force scrolling (`:169-204`).
Not read: `labelWrap.ts` (wrap and truncate helpers), so exact word-break rules are not determined.

## 2. LineChart

Wrapper `genui-lib/Charts/LineChartCondensed.ts`.

1. Arguments: `labels`, `series`, `variant?: "linear" | "natural" | "step"` (default natural),
   `xLabel?`, `yLabel?`, `height?`.
2. Curve (`Charts/utils/seriesGeometry.ts:41-50`): natural maps to d3 `curveMonotoneX`, linear to
   `curveLinear`, step to `curveStep`.
3. Stroke width 2, `fill: none`. `showDots` default false, `dotRadius` 3, dot stroke `$foreground`
   width 1 (`LineChart/parts/LineSeries.tsx`, `lineChart.scss`). A point with no present
   neighbours always draws a dot so a lone point stays visible.
4. Missing value (null): the line breaks (d3 `line.defined`); no interpolation across gaps.
5. X scale `scalePoint`, range `[w/2, W - w/2]`, padding 0 (`useXScale.ts`), so the first and last
   points sit half a slot in from the edges.
6. Hover: nearest data index (`findNearestDataIndex`) along x; active dots (outer ring fill
   `$foreground` + border stroke, inner dot in the series colour) glide and fade (spring);
   crosshair default off (dashed `4 4` when on).
7. Entrance (disabled): 1s `draw-line`.

## 3. AreaChart

Wrapper `genui-lib/Charts/AreaChartCondensed.ts`. Arguments identical to LineChart.

1. Defaults `Charts/AreaChart/AreaChart.tsx:49,57`: `variant` natural, `stacked = true`,
   `stackOffset "none"`.
2. Fill: vertical linear gradient, top stop (5%) opacity 0.6, bottom stop (95%) opacity 0
   (`AreaChart/parts/GradientDefs.tsx:4-5,45-46`); flipped for all-non-positive unstacked series.
3. Edge line width 2; stacked series are clipped to the runs where they are drawn (null splits
   runs). Lone dot radius 3.
4. Y domain uses the stacked totals when stacked (section 0.3).
5. Entrance (disabled): fill and stroke fade 0.6s with 0.4s delay plus draw-line.

## 4. RadarChart

Wrapper `genui-lib/Charts/RadarChart.ts`: arguments `labels`, `series` only (no variant/height).
`isAnimationActive: false`.

1. Component defaults (`Charts/RadarChart/RadarChart.tsx:19-37`): `gridShape "polygon"`,
   `gridLevels 5`, `grid` true, `legend` true, `variant "line"`, `areaOpacity 0.2`, `showDots` false,
   `dotRadius 4`, `maxChartSize 500`, `minChartSize 150`. The wrapper does not set `variant`, so
   the polygon is stroke only (fill opacity 0).
2. Geometry (`hooks/polar/useRadarChartOrchestrator.ts:85-110`): `chartSize = max(150, min(500,
   availW, availH))`, square svg, centre at `chartSize/2`, `maxRadius = chartSize * 0.35`. Radial
   scale linear `[0, maxValue || 1] -> [0, maxRadius]`; the domain is NOT niced, so the outer ring
   equals the data maximum.
3. Axes: angle of axis i = `2*PI*i/n - PI/2` (first axis at 12 o'clock, clockwise)
   (`utils/polarUtils.ts:36-45`). Grid: 5 rings at `(k/5) * maxRadius`, polygonal (n vertices) and
   a spoke from the centre to each axis (`RadarChart/parts/RadarGrid.tsx:19-54`). Ring and spoke
   stroke solid 1px `$border-interactive` (`radarChart.scss`).
4. Series: polygon of one vertex per axis; stroke width 2 in the series colour; dots stroke
   `$foreground` width 1.5 (when `showDots`). Missing value leaves no vertex: the polygon becomes
   open polyline runs filled from the centre (`RadarSeries.tsx:56-127`); a lone present axis draws
   a dot of `dotRadius`.
5. Hover: mouse angle snaps to the nearest axis (`RadarChart.tsx:60-66`); a hovered axis shows
   active dots (outer r 4 ring, inner r 2 in series colour) per series; with `showDots` the
   hovered axis dot grows x1.5 and others fade to 0.3. Tooltip lists series for that axis.
6. Axis labels: label extra-small; anchor middle when `|cos| < 0.1`, else start or end by the sign
   of cos (`polarUtils.ts:40-45`). Layout (`Charts/utils/radarLabelLayout.ts:141-217`):
   - Anchor radius `r = maxRadius + pad`, `pad = min(16, max(6, 0.15*chartSize - lineHeight))`
     (`:175-177`); anchor `(r cos a, r sin a)` relative to the centre.
   - Vertical align: `sin < -0.3` bottom, `sin > 0.3` top, else middle (`:197-199`).
   - Max lines: 1 when `|sin| >= 0.7`, else 2 (`:203`).
   - Truncation budget in px (per anchor, container-relative; the svg has `overflow: visible` and
     is centred, so `svgLeft = (containerWidth - chartSize)/2`): start-anchored
     `containerWidth - anchorX - 4`; end-anchored `anchorX - 4`; middle-anchored
     `2*(min(anchorX, containerWidth - anchorX) - 4)` (`:205-214`). `EDGE_MARGIN = 4`.
   - A label whose budget is below `MIN_RADAR_LABEL_BUDGET = 12` px is hidden entirely (`:144`).
   - Truncation is an ellipsis; the text-measuring helper is `labelWrap` (not read).
7. Legend: `DefaultLegend`, series toggle.

## 5. HorizontalBarChart

Wrapper `genui-lib/Charts/HorizontalBarChart.ts`: arguments `labels`, `series`, `variant?:
"grouped" | "stacked"`, `xLabel?`, `yLabel?` (no `height`).

Geometry from `Charts/BarChart/parts/horizontalBarGeometry.ts` (read in full, 267 lines). Impl
files `HorizontalBarChartImpl.tsx`, `HorizontalBarSeries.tsx`, `HorizontalCrosshair.tsx`,
`useHorizontalBarChartOrchestrator.ts` and `horizontalBarChart.scss` were NOT read.
1. Constants (`:16-40`): `BAR_HEIGHT 16`, `BAR_GAP 10` (between grouped bars in one category),
   `GROUP_PADDING 16` (below each category group), `SINGLE_ROW_MIN 80`, `X_AXIS_HEIGHT 40` (fixed
   bottom value-axis band; scroll body height = chartHeight - 40), `BAR_RADIUS 4`,
   `MIN_LINE_DIMENSION 8`, `LINE_PADDING 6`.
2. One category group height (`:53-61`): grouped `n*(16+10) - 10 + labelHeight + 16`; stacked
   `16 + labelHeight + 16`. The category label sits ABOVE its bar(s) (`labelHeight` is measured by
   the caller), so rows are label-over-bar, not a left label column.
3. Content height `rowCount * groupHeight`, floored at 80 for exactly one row (`:68-73`). The body
   scrolls vertically; extra space is split evenly top and bottom, and when content overflows the
   pad is `{top 10, bottom 10}` (`:81-88`). Row i top = `topPad + i*groupHeight`; snap-scroll
   targets are `i*groupHeight` and step one row at a time (`:93-117`).
4. Values (`:125-171`): non-finite becomes 0, sign kept (negatives draw left of the zero line). The
   value domain always includes 0: grouped `[min(0,minV), max(0,maxV)]`; stacked uses per-row
   signed sums (positives rightward, negatives leftward). The caller applies `.nice()`.
5. Stacked segments (`:197-226`): positives and negatives split by sign in `dataKeys` order; zero
   joins positives; the outermost segment of each sign group rounds its far end.
6. Corner radii `[tl,tr,br,bl]` (`:237-258`): grouped positive `[0,r,r,0]`, negative `[r,0,0,r]`;
   stacked only the outermost segment (or a lone segment) rounds, inner `[0,0,0,0]`.
7. A bar's internal decorative line shows only if bar width >= 8 (`:265-267`), inset 6 from each end.
8. Not determined: value-axis tick count and label format on the bottom axis (assume the shared
   `numberTickFormatter` of 0.3), crosshair look, category-label font and truncation, scrollbar.

## 6. Series

`Series {category: string, values: (number|null)[]}` (`genui-lib/Charts/dataSchemas.ts`). Renders
null. `category` becomes the series name (legend label, tooltip name); `values[i]` pairs with
`labels[i]`. A `null` or absent entry is missing data (section 0). Colours by series order (0.2).

## 7. PieChart

Wrapper `genui-lib/Charts/PieChart.ts`.

1. Arguments: `labels: string[]`, `values: number[]`, `variant?: "pie" | "donut"` (default pie),
   `appearance?: "circular" | "semiCircular"` (default circular). `data[i] = {category: labels[i],
   value: values[i]}` with non-number values becoming 0. Legacy fallback: `labels` given as Slice
   elements. While a query is loading it shows `PieChartSkeleton`; with no data it renders null.
2. Layout: `legendVariant` default "stacked" (section 0.5: row at width >= 400, else column).
3. Size: `chartSize = max(minChartSize 150, min(maxChartSize 500, availW, semi ? availH*2 : availH))`;
   fallback container 300x300 (`hooks/core/useCategoricalChartOrchestrator.ts:90-98`).
   `outerRadius = chartSize * 0.45` (`Charts/PieChart/PieChart.tsx`).
4. Angles: start at 12 o'clock, clockwise, `sort(null)` on the d3 pie, but the INPUT is first sorted
   by value DESCENDING (`utils/polarUtils.ts:10-16`, `hooks/core/useCategoricalChartData.ts:39`);
   colours follow the sorted index. semiCircular spans `-PI/2 .. PI/2`; svg height
   `chartSize/2 + 10`, centre y `svgHeight - 10`.
5. Donut: a full-circle track of `$sunk`-coloured wedges, with the coloured band occupying only the
   outer 10% of the radius (`DONUT_BAND_INNER = 0.9`); hole radius `0.28 * innerRadius`. Donut
   `padAngle` 0.5 degrees; pie default `paddingAngle` 0; `cornerRadius` default 0.
6. Values: missing becomes a slice with `missing: true`, value 0. Percentages are `value/total` over
   the VISIBLE set; an all-zero total gives 0% and zero-sweep slices.
7. Hover: the slice moves out 8px along its bisector (spring); other slices get `fill-opacity 0.4`,
   the hovered slice `brightness(1.08)`. Tooltip: label plus value, or percentage when
   `format="percentage"`.
8. Legend: stacked legend with value text per 0.5; clicking hides a slice and the pie recomputes
   over the visible set.
9. Entrance (disabled): `pie-appear` 0.6s, stagger `i*50ms`.

## 8. RadialChart

Wrapper `genui-lib/Charts/RadialChart.ts`: arguments `labels`, `values` (Slice-element fallback as
Pie); returns null when empty.

1. Defaults (`Charts/RadialChart/RadialChart.tsx`): `variant` circular, `cornerRadius 10`, `grid`
   false, `maxChartSize 500`, `minChartSize 150`, `BAR_GAP = 2` (`:19`), `gridLevels 5` in
   `RadialGrid`. Stacked legend as Pie. Slices sorted by value descending.
2. Geometry (`RadialChart/parts/RadialBars.tsx`): `maxRadius = chartSize * 0.45`, `minRadius =
   0.25 * maxRadius`, `barThickness = (maxRadius - minRadius) / n`. Bar i: inner `minRadius +
   i*thick + gap`, outer `minRadius + (i+1)*thick`. Sweep = `value / maxValue * totalSweep`
   (so the largest value fills the whole sweep). Angles start at 0, or `-PI/2` for semiCircular.
3. Grid when enabled (`parts/RadialGrid.tsx:11-54`): 5 circles (or arcs when semicircular) at
   `minRadius + (maxRadius - minRadius) * k/5`, dashed `4 4`.
4. Hover and tooltip as Pie; legend click toggles bars.

## 9. SingleStackedBarChart

Wrapper `genui-lib/Charts/SingleStackedBarChart.ts`: arguments `labels`, `values`; Slice fallback;
null when empty. Implementation `Charts/SegmentedBar/SegmentedBar.tsx` (`SingleStackedBar =
SegmentedBar`, `SingleStackedBar.tsx:7`).

1. A div track, NOT svg. Segment width = share of total: `value / sum` where value =
   `max(0, Number(v))` or 0 (`SegmentedBar/parts/segmentedBarGeometry.ts:14-28`); total <= 0 gives
   0-width segments. A missing value renders NO segment and the legend says "No data"
   (`SegmentedBar.tsx:182-183`, `:89-90`).
2. Style (`segmentedBar.scss`): track 20px high, background `$background`, radius `$radius-s`,
   `$shadow-s`, padding `$space-2xs`, gap `$space-3xs`; segment min-width 2, `$shadow-s`, first and
   last radius `$radius-xs`, plus a centred 1px line `$border-accent-emphasis` inset 5px each side.
3. Colours: `barChartPalette` ramp by input index (0.2).
4. Hover: hovered segment stays opacity 1, others 0.5; tooltip above the segment centre
   (`placement top`) with rows "Value" (`numberTickFormatter`) and "Percentage" (`toFixed(1)%`).
5. Legend: default variant is `DefaultLegend` below a `Separator`, with container gap `$space-m`;
   the "stacked" variant uses `StackedLegend` with `margin-top $space-s`. Default legend entries
   carry percentage; no click toggle (only hover highlight).

## 10. Slice

`Slice {category, value}` virtual element used by the legacy form of Pie, Radial, SingleStackedBar
(`genui-lib/Charts/*.ts`). Renders null. See sections 7-9.

## 11. ScatterChart

Wrapper `genui-lib/Charts/ScatterChart.ts`: arguments `datasets: ScatterSeries[]`, `xLabel?`,
`yLabel?`. Keeps only points whose `x` and `y` are both finite (`toChartNumber`); `z` is dropped
when invalid. Passes `xAxisDataKey "x"`, `yAxisDataKey "y"`. Null when there are no datasets.

1. Component (`Charts/ScatterChart/ScatterChart.tsx`): `dotRadius 4`, `grid` true, `legend` true,
   `showYAxis` true.
2. Domain (`hooks/cartesian/useScatterChartOrchestrator.ts:112-161`): min and max over ALL
   datasets, hidden or not (stable axes); empty falls back to 0..100; both axes
   `scaleLinear().domain([min,max]).nice()`. Unlike bar/line the domain does NOT include 0.
   `X_AXIS_HEIGHT = 28`, `CHART_MARGIN_TOP = 10`. Y axis width measured from
   `scale.ticks()` default count.
3. Grid: horizontal and vertical dashed lines (`scatterChart.scss`, `ScatterChart.tsx:133,142`).
4. Dots (`ScatterChart/parts/ScatterDots.tsx:20-75`): circle radius `dotRadius`, fill dataset
   colour, stroke `$foreground` width 1.5; hovered dot radius x1.5; when any dot is hovered, dots of
   OTHER datasets drop to 0.3 fill and stroke opacity.
5. z: a grep for `z` in `ScatterChart.tsx` and `parts/*.tsx` finds no use, so z does not affect
   size or colour on screen. It only survives in the data array.
6. Hover: nearest dot in 2D within `SNAP_RADIUS = 30` px (`useScatterChartOrchestrator.ts:16,164-197`);
   tooltip label is the dataset name, items are `{xLabel ?? "X", x}` and `{yLabel ?? "Y", y}` in the
   dataset colour. Touch move behaves the same. Legend toggles datasets.
7. Empty state when no dataset has any plottable point (`isEmptyOverride`, `:79`).
8. Entrance (disabled): dot stagger `originalIndex * 80ms`.

## 12. ScatterSeries

`ScatterSeries {name: string, points: Point[]}`; renders null. `name` is the legend and tooltip
label, and the colour key (one colour per dataset, section 0.2).

## 13. Point

`Point {x: number, y: number, z?: number}`; renders null. See section 11 for filtering and z.

## 14. MarkDownRenderer

Genui wrapper `genui-lib/MarkDownRenderer/index.tsx` + `schema.ts`: arguments `textMarkdown: string`,
`variant?: "clear" | "card" | "sunk"`. It passes straight to
`components/MarkDownRenderer/MarkDownRenderer.tsx`, with NO `options`.

1. Engine: `react-markdown` (`MarkDownRenderer.tsx:3`). The OpenUI wrapper supplies no
   `remarkPlugins`, so there is no `remark-gfm` and no `remark-breaks` here. Consequences,
   following react-markdown defaults: CommonMark only. GFM tables, strikethrough, task lists and
   autolink literals do NOT parse (the `table/thead/th/tbody/tr/td` component overrides at
   `:78-83` exist but are only reachable when a caller adds remark-gfm). A single newline inside a
   paragraph is a soft break (whitespace), not `<br>`. Raw HTML is not rendered (react-markdown
   default, no `rehype-raw`).
   Features that render: paragraphs, ATX/setext headings h1-h6, emphasis, strong, inline code,
   fenced and indented code, blockquote, ordered/unordered/nested lists, thematic break, links,
   images, hard breaks written as two trailing spaces or a backslash.
2. Variants (`:33-37`, scss `markDownRenderer.scss:23-33`): `clear` no extra class; `card`
   background `$foreground`, radius 0.5rem (8px), padding 1rem (16px); `sunk` background `$sunk`,
   same radius and padding. `className` adds to the root `openui-markdown-renderer`.
3. Code: `code` override (`:50-64`). A block is detected when the class matches `language-(\w+)` or
   there is no class and the text contains a newline; language defaults to "text"; the string is
   `trim()`med and rendered with `CodeBlock` using `oneLight` (light) or `vscDarkPlus` (dark) from
   `react-syntax-highlighter` prism styles, chosen by `useTheme().mode` (`:47-48`). Otherwise an
   inline `<code class=openui-markdown-renderer-code>`: radius 4, padding 2px 4px, background
   `$sunk`, 1px `$border-default`, text `$text-neutral-primary`, type `body link`
   (`scss:3-10`). Code block padding 25px, margin 8px top and bottom, 0 at first/last child
   (`scss:128-140`). Not determined: highlighter token colours and the CodeBlock header/copy
   button (CodeBlock internals not read).
4. Links: always `target="_blank" rel="noopener noreferrer"`, colour `$text-info-primary`, no
   underline until hover, type `body link` (`MarkDownRenderer.tsx:65-77`, `scss:36-45`).
5. Block spacing (`scss:48-202`): root colour `$text-neutral-primary`, type `body default`
   (16px/1.5). Headings all use `heading extra-small` (16px, weight 600, 1.25) regardless of level,
   margin-bottom 18px (8px when directly followed by a paragraph). Paragraph margin-bottom 0, or
   18px when followed by another paragraph. `strong` is `body heavy` (weight 560). Lists: `ul`
   disc, `ol` decimal, padding-left 20px, margin-bottom 24px (ul) or 20px (ol); `li` margin-bottom
   8px, marker colour `$text-neutral-secondary`; nested lists margin-top 8px. `hr` margin 48px top
   and bottom. Blockquote: 4px left border in `color-mix(oklab, text-neutral-primary 70%,
   transparent)`, padding-left 16px, margin 25px top/bottom, italic, line-height 1.625, curly
   open/close quote glyphs added by `::before/::after` on first/last child. Table container
   margin-bottom 20px. First child margin-top 0, last child margin-bottom 0.

### 14.1 InlineMarkdownRenderer (subset)

`components/InlineMarkdownRenderer/InlineMarkdownRenderer.tsx:22-62`. Wraps `MarkDownRenderer` in a
`<span class="openui-inline-markdown-renderer">` (+ `--dark` modifier in dark mode). Returns null
for empty content. Plugins: `remarkCitations`, `remarkBreaks {breaks: false}`, `remarkGfm
{singleTilde: false}`. Components `p, h1-h6, ul, ol, li` are replaced by a Fragment, so block
structure disappears and only inline output remains. So it renders: bold, italic, inline code,
links, `~~strikethrough~~` (single `~` stays literal), GFM autolinks, citations (`span` is
`TextContentCitation`). Headings and list markers lose their element, so their text runs inline.
Code fences still go through `CodeBlock` (the `code` override is unchanged) so a fenced block would
still render as a block; this was not exercised, only read.

### 14.2 TextContent variant (not in the requested list, but the only other full-Markdown path)

`components/TextContentWrapper/TextContentWrapper.tsx:24-45`: plugins `remarkGfm {singleTilde:
false}`, `remarkMath {singleDollarTextMath: false}`, `remarkBreaks {breaks: true}`, `remarkCitations`;
`rehype-katex` loaded lazily on mount. So TextContent supports tables, strikethrough, task lists,
hard line breaks from single newlines, and `$$` math. The `MarkDownRenderer` genui component does
not.

## 15. DatePicker

Genui `genui-lib/DatePicker/index.tsx` + `schema.ts:5-10`; component
`components/DatePicker/DatePicker.tsx`.

1. Arguments: `name: string`, `mode?: "single" | "range"` (default single, `index.tsx:25`),
   `rules` (structured rules, `../rules`), `value` (reactive, `z.unknown().optional()`).
2. State: `useStateField(props.name, props.value)` (`index.tsx:24`); `handleChange` calls
   `field.setValue(val)` and, when rules exist, `formValidation.validateField(name, val, rules)`
   (`:37-42`). Rules register with the enclosing form via `registerField` only when not streaming
   (`:29-36`) and unregister on cleanup. The value handed in and out is whatever react-day-picker
   gives: a `Date` for single, a `{from, to}` `DateRange` for range (`DatePicker.tsx:7-17`,
   `DatePickerRenderer.tsx:19-42`). Serialisation: NONE. `useStateField` (`react-lang/dist/index.mjs:1308-1312`)
   calls `resolveStateField` (`lang-core/dist/index.mjs:1455-1478`): when `value` is a `$binding`
   (reactive assign) the setter evaluates the binding expression with `$value` = the raw `Date` /
   `{from,to}` object and `store.set(target, ...)`; otherwise it calls `ctx.setFieldValue(formName,
   undefined, name, value)`. No `toISOString`, no formatting. Reading back, `value` is
   `fieldGetter(name) ?? bindingValue`, i.e. the stored object, or the literal/initial `value` the
   model wrote. `field.value as any` goes straight to `selected=` (`index.tsx:48,57`), so a model
   string such as `"2026-12-13"` is handed to react-day-picker unparsed. What react-day-picker does
   with a string is not determined (not read); the trigger text uses date-fns `format`, which throws
   a RangeError on an invalid date, so assume non-Date input is unsupported.
   Rules (`parseStructuredRules`, `lang-core/dist/validation-Bv8wBmzC.mjs:4270-4280`: object keys
   with `true` become `{type}`, other non-false values `{type, arg}`; `false/null/undefined`
   skipped): validators in `:4185-4249`. On a `Date` (an object with no own keys), `isEmpty()`
   (`:4178-4184`) is TRUE, so `required` fails with "This field is required" even for a chosen
   date; `email/url/numeric/min/max/minLength/maxLength/pattern` all return no error on it. On a
   range `{from,to}` (has keys) `required` passes. Unknown rule types log a warning and are
   skipped. Validation runs in `handleChange` and on form submit via `registerField`.
3. Inline vs popover: always a popover. A trigger input is shown; the calendar is a floating menu
   (`helpers/components/FloatingDatePickerRenderer.tsx`). No inline calendar variant is used.
4. Trigger input (`floatingDatePickerRenderer.scss`): full width, flex between text and a 16px
   `ChevronDown` that rotates 180 degrees when open; padding `$space-s $space-m` (8, 12); radius
   `$radius-m` (8); background `$sunk`; 1px `$border-default`; `$shadow-s`; type `body default`;
   colour `$text-neutral-primary`, or `$text-neutral-secondary` when nothing is selected. Open or
   hover: border `$border-interactive`. Text ellipsis, nowrap.
5. Text shown (`helpers/utils/helperFn.tsx:66-87`, date-fns `format`): single `"MMM d, yyyy"`
   (e.g. "Dec 13, 2026"), empty "Select a date". Range: no `from` gives "Select a range"; only
   `from` or `from == to` shows one date; otherwise `"MMM d, yyyy - MMM d, yyyy"`. "Has selection"
   styling for range requires BOTH `from` and `to` (`FloatingDatePickerRenderer.tsx:14-17`).
6. Popover: floating-ui `placement bottom-start`, `offset(5)`, `flip()`, absolute strategy,
   portalled to `document.body`, z-index 50, width fit-content. Opens on trigger click. Closes on
   `mousedown` or `touchstart` outside both the trigger container and the menu (`:101-116`). It
   does NOT close when a date is picked (no handler sets open false on select). Menu: background
   `$foreground`, radius `$radius-2xl` (14), 1px `$border-interactive`, `$shadow-s`, overflow
   hidden, open animation 0.18s ease-out scale 0.95 to 1 and fade in; the inner calendar's own
   border is removed.
7. Calendar (`components/Calendar/Calendar.tsx`): `react-day-picker` `DayPicker` with
   `captionLayout="dropdown"` and custom `MonthsDropdown` / `YearsDropdown`
   (`components/helperComponents.tsx`). `startMonth = new Date(1900, 0)`, `endMonth = new Date(2100,
   11)` (`DatePickerRenderer.tsx:23-24,40-41`): the selectable window is Jan 1900 to Dec 2100.
   Nothing else is passed: no `weekStartsOn`, no `locale`, no `disabled`, no `min/max`, no
   `numberOfMonths`; so react-day-picker defaults apply (en-US locale, week starts Sunday, one
   month, no disabled days). `rules` are not turned into calendar constraints; they only drive
   form validation.
8. Calendar styling (`datePickerBaseStyle.scss`, `calendarBaseStyle.scss`): day cell size
   `--openui-date-picker-day-size: calc($space-2xl + $space-2xs)` = 36 + 4 = 40px; cell radius
   `$radius-m` (8px). Months dropdown is a list; years dropdown is a 4-column grid (2 columns on
   mobile), items padding `$space-s $space-m`, radius `$radius-s`, hover `$highlight-subtle`,
   highlighted `$highlight`; dropdown panels padding `$space-2xs`, background `$foreground`,
   border `$border-interactive`, radius `$radius-m`, `$shadow-m`. Triggers min-height 26px
   (`$space-l + $space-s`), focus-visible outline 2px `$border-accent`. Single mode classes:
   `openui-date-picker-single-day`, `...-single-day-selected`, `...-today`, `...-disabled`; range
   mode classes `...-range-start / -middle / -end`. Colours (`helpers/utils/datePickerBaseStyle.scss`,
   lines 83-104 of the excerpt read): selected day and range start/end: background
   `$interactive-accent-default` (brand blue), text `$text-accent-primary`; range start rounds
   its left corners, end its right corners (cell radius 8), middle is `$highlight` with square
   corners; today (not selected): background `$sunk`, radius 8; disabled text
   `$text-neutral-tertiary`; day button label default type, 1px transparent border, hover
   `$highlight-subtle`, focus-visible 2px `$border-accent` outline offset 2 (`$space-3xs`).
   Container padding `$space-l` (18), background `$foreground`. NAV BUTTONS ARE HIDDEN
   (`.openui-date-picker-button-next/previous { display: none !important }`): month and year are
   changed only through the two dropdowns, so there is no nav button size to match.
9. Keyboard and focus: delegated to react-day-picker (v9 default behaviour: arrow keys move focus
   by day/week, Home/End week start/end, Page Up/Down month, Shift+Page year, Enter/Space select).
   The OpenUI code adds none. I did NOT read `node_modules/react-day-picker` source to confirm the
   map; it is from the library's documented defaults, so treat as not verified.
10. Range interaction: react-day-picker `mode="range"` semantics (click start then end); the
    OpenUI layer does not post-process the range.

## 16. MetricIndicatorInline

Genui `genui-lib/MetricIndicator/index.tsx:30-52`, schema `schema.ts:15-19`; component
`components/MetricIndicator/MetricIndicator.tsx`.

1. Arguments: `value: string`, `subtext?: string`, `trend?: {direction: "up"|"down", value:
   number}`.
2. Layout (`metricIndicator.scss`): column; inline variant uses `gap 0` and a single row with
   `align-items: baseline`, `gap $space-2xs` (4px), `flex-wrap: wrap`. Order in the row:
   `value`, trend, subtext (`MetricIndicator.tsx:44-61`).
3. Value: colour `$text-neutral-primary`, type `number heavy` (mixin `cssUtils.typography(number,
   heavy)` = `numbers-default-heavy`: 560 16px/1.5, variation medium; see 27.4 mapping).
4. Trend: text `"+{value}%"` for up and `"-{value}%"` for down (the sign is added by the component,
   the number is printed with JS default formatting, so 12.5 prints "12.5"); colour
   `$text-success-primary` (up) or `$text-danger-primary` (down); type `number small`; margin-bottom
   1px. There is no arrow glyph.
5. Subtext: colour `$text-neutral-secondary`, type `body small`, min-width 0.
6. Streaming/empty: `value` is required; absent trend or subtext simply omit their node.

## 17. MetricIndicatorWithStrikethrough

Same file. Arguments: as Inline plus `previousValue?: string`.

1. Layout: column, `gap $space-3xs` (2px); first row `display flex; flex-wrap: wrap;
   align-items: flex-end; gap $space-xs` (6px); subtext moves to its OWN line below the row.
2. Row order: `value`, `previousValue` (if present), trend. `previousValue` is struck through
   (`text-decoration: line-through`), colour `$text-neutral-secondary`, type `number small`,
   margin-bottom 1px.
3. Everything else as section 16.

## 18. SnippetCardItem

`genui-lib/SnippetCardBlock/schema.ts:9-21`. Arguments: `id?: string`, `lhs: IconText | ImageText`,
`rhs?: Text | BoldText`. Virtual (renders null); its data is read by the block.

## 19. SnippetCardBlock

`genui-lib/SnippetCardBlock/index.tsx`, `schema.ts:23-29`; component
`components/SnippetCardBlock/SnippetCardBlock.tsx` using `CardBlockLayout` (section 24) with
`size small`, `cardType value-card`, `maxPerRow 2`.

1. Arguments: `items: SnippetCardItem[]` (min 2), `layout: "grid"` (only value; default grid),
   `responsive: boolean` (default true), `action?` (action plan), `gap?: number|string`.
2. Card (`snippetCardBlock.scss`, class `openui-value-card`): flex row, space-between, align
   centre, gap `$space-m`, padding `$space-s-m` (10px), 1px `$border-default`, radius `$radius-2xl`
   (14px), background `$sunk-light`, overflow hidden. Clickable cards: background `$foreground`,
   border `$border-interactive`, `$shadow-s`, pointer; hover removes the shadow and scales to 0.995;
   focus-visible outline 2px `$border-accent` offset 2px.
3. lhs: flex 1, min-width 0, takes the whole left; rhs: flex-shrink 1, right-aligned, margin-left
   `$space-m`, colour `$text-neutral-primary`, type `number large-heavy`. The rhs node is rendered
   with `size: "xs"` injected (`index.tsx:75`). Text in both slots is single line with ellipsis
   (`white-space: nowrap`). A truncated lhs or rhs shows a tooltip whose heading and content are the
   element's `title`/`subtitle` (lhs) or `value`/`subtext` (rhs) (`index.tsx:76-83`).
   A `ChevronRight` icon (size 14, `$text-neutral-secondary`) shows when clickable
   (`SnippetCardBlock.tsx:102`).
4. Action: only active when `props.action` is set AND not streaming
   (`index.tsx:38`). Click calls `triggerAction(label, formName, withItemContext(action, ctx))`
   where `label = lhs.title ?? id ?? "Snippet card {i+1}"` and `ctx = {itemIndex, itemId,
   itemTitle (lhs.title), itemSubtitle (lhs.subtitle), itemValue (rhs.value)}` (`:40-55`).
   See section 25 for how the context merges into the action.
5. Layout rules: section 24.

## 20. OverviewCardItem

`genui-lib/OverviewCardBlock/schema.ts:9-21`. Arguments: `id?`, `top: IconText | ImageText | Text`,
`bottom?: MetricIndicatorInline`.

## 21. OverviewCardBlock

`genui-lib/OverviewCardBlock/index.tsx`, `schema.ts:23-29`; component
`OverviewCardBlock.tsx`: `size small`, `cardType overview-card`, `maxPerRow 3`.

1. Arguments: `items` (min 2), `layout: "grid" | "carousel"` (default grid), `responsive` (default
   true), `action?`, `gap?`.
2. Card (`overviewCardBlock.scss`): column, min-width 158px, padding `$space-s-m` (10),
   1px `$border-default`, radius `$radius-2xl`, background `$sunk-light`. Clickable:
   background `$foreground`, border `$border-interactive`, `$shadow-m`, hover removes shadow and scales
   to 0.995. Inside: vertical flex, `justify-content: space-between`, gap `$space-l` (18). Top row
   is a flex row with the top slot (min-height `$space-xl` 24px) and, when clickable, a
   `ChevronRight` size 14 (`OverviewCardBlock.tsx:74`). Bottom slot holds the metric (a
   `MetricIndicatorInline`, props `value`, `subtext`, `trend` copied over, `index.tsx:81-87`),
   column gap `$space-2xs`.
3. Carousel item width for this card type is 15rem (12.5rem when the container is under 30rem)
   (`smallCardBlock.scss:108-117`), instead of the 17.5rem small default.
4. Action context: `{itemIndex, itemId, itemTitle (top.title ?? top.value), itemSubtitle
   (top.subtitle ?? top.subtext), itemMetricValue (bottom.value)}`; label is the title or id or
   "Overview card {i+1}" (`index.tsx:29-60`).

## 22. ContextCardItem and ContextCardBlock

`genui-lib/ContextCardBlock/schema.ts`, `index.tsx`; component `ContextCardBlock.tsx`: `size small`,
`cardType context-card`, `maxPerRow 3`.

1. Item arguments: `id?`, `title: string | Tag`, `body?: string` (inline markdown), `bgColor?:
   "gray"` (the genui schema allows only gray, `schema.ts:6`; the component type also knows info,
   success, warning, danger), `bgImageSrc?`, `bgImageAlt?`.
2. Block arguments: `items` (min 2), `layout: grid|carousel` (default grid), `responsive`
   (default true), `action?`, `gap?`.
3. Card (`contextCardBlock.scss`): flex, min-width 196px, padding `$space-m` (12), no border,
   radius `$radius-xl` (12), overflow hidden. Static background `$highlight-subtle`; clickable
   `$highlight`, hover scale 0.995, pointer. `gray` variant: background `$highlight`, text
   `$text-neutral-primary`. Image variant (a valid `bgImageSrc`, via `toCssUrl`, wins over bgColor,
   `ContextCardBlock.tsx:33-34`): `background-size: cover; position: center`, text
   `$text-white`, a full-card overlay `$overlay` (40% black light, 60% dark), title opacity 0.6, tags
   restyled as black-40% pills with `backdrop-filter: blur(2px)`.
4. Structure: vertical flex gap `$space-l` (18), `justify-content: space-between`, so the title sits
   at the top and the body at the bottom. Top slot min-height `$space-xl` (24). Title string renders
   as `body small` in `$text-neutral-secondary`; a Tag renders in the tag wrapper (pointer events
   off, full width). Body renders through `InlineMarkdownRenderer` (`:73`) in `body heavy`
   (weight 560, 16px). Clickable adds a `ChevronRight` 16px at opacity 0.7, `currentColor`.
5. Action context: `{itemIndex, itemId, itemTitle (title string or Tag text), itemBody, itemBgColor,
   itemBgImageSrc, itemBgImageAlt}` (`index.tsx:38-55`); label is the title text, or id, or
   "Context card {i+1}".
6. A missing `title` or empty string renders no title node (`ContextCardBlock.tsx:36-43`).

## 23. CompositeCardItem / CompositeCardBlock, VisualCardItem / VisualCardBlock

### 23.1 CompositeCardItem
`genui-lib/CompositeCardBlock/schema.ts:36-43`. `id?`, `header?: IconText | ImageText |
ImageTextLarge | Text | Image`, `body: array of (Text | BoldText | MetricIndicatorInline | IconText
| Image | AreaChart | BarChart | LineChart | ListBlock | TagBlock | EntityList)` (default `[]`),
`footer?: {price?: BoldText | MetricIndicatorWithStrikethrough, button?: Button}`.

### 23.2 CompositeCardBlock
`CompositeCardBlock.tsx`: `size medium`, `cardType composite-card`, `maxPerRow 2`.
Arguments: `items` (min 2), `layout grid|carousel` (default grid), `responsive` (true), `action?`, `gap?`.

1. Card (`compositeCardBlock.scss`): column, gap `$space-m`, min-width 15rem, height 100%, padding
   `$space-m`, 1px `$border-default`, radius `$radius-3xl` (16), background `$sunk-light`. Clickable:
   background `$foreground`, border `$border-interactive`, `$shadow-m`, hover scale 0.995 without
   shadow. Sections in order: header (flex-shrink 0, column gap `$space-m`), body (flex 1, column gap
   `$space-m`), footer (`margin-top: auto`, column gap `$space-s`, children 100% wide;
   `CompositeCardBlock.tsx:20-27`): price on top, button underneath.
2. Prop injection (`index.tsx:29-60` of the genui file): in the BODY, Text and BoldText get
   `size: "xs"`; Area/Bar/Line charts get `height: 180`; ListBlock gets `size: "small"`;
   EntityList gets `size: "small"` with header and footer cleared; TagBlock gets `size: "sm"`;
   Button gets `size: "small"` (also in the footer). Metric indicators are left as given.
   In the FOOTER only charts/lists/buttons are touched, so a BoldText price keeps its own size.
3. Inline markdown inside the card is forced to a calm style: `strong` and `em` inherit the font,
   bold uses `font-weight-medium` (560) and `font-variation-medium`, italics stay italic, inline code
   uses `code small` with line-height 1 (`compositeCardBlock.scss:277-297`).
4. Action context: `{itemIndex, itemId, itemHeaderTitle, itemHeaderSubtitle, itemHeaderAlt,
   itemBodyCount, itemFooterPrice (price.value), itemFooterButtonLabel (button.label)}`; header text
   is read from the header element's `title` or `value`, `subtitle` or `subtext`, `alt`
   (`index.tsx:62-79`). Label: header title, or alt, or id, or "Composite card {i+1}".
5. A footer or body Button inside a clickable card fires BOTH its own action and the card action.
   Evidence: the card div has `onClick` (`components/CompositeCardBlock/CompositeCardBlock.tsx:68`)
   and the footer button is a DOM descendant (`:75-81`); genui `Button` `onClick` runs form
   validation then `triggerAction(label, formName, action)` and does not stop propagation
   (`genui-lib/Button/index.tsx:18-40` of the excerpt); a grep for `stopPropagation` and `closest(`
   over `components/CompositeCardBlock`, `genui-lib/cardActionUtils.ts` and
   `genui-lib/CompositeCardBlock` found nothing, and `components/Button/Button.tsx` has no
   `onClick` handling of its own. Order: Button first (child), then the card (bubbling).
   Primary-variant Buttons may be blocked by form validation (`return` before `triggerAction`),
   but the click still bubbles to the card. Keyboard: `cardKeyDownHandler` on the card
   (`:69`) also sees key events from a focused child; whether it filters by `event.target` was not
   read, so key bubbling is not determined. Runtime was not executed; this is from the code.

### 23.3 VisualCardItem
`genui-lib/VisualCardBlock/schema.ts:7-13`: `body: BoldText` (required), `id?`, `bgImageSrc?`,
`tag?: Tag`, `bgImageAlt?`.

### 23.4 VisualCardBlock
`VisualCardBlock.tsx`: `size medium`, `cardType visual-first-card`, `maxPerRow 3`. Arguments: `items`
(min 2), `layout`, `responsive`, `action?`, `gap?`.

1. Card (`visualCardBlock.scss`): relative, flex column, min-height 280px, height 100%, radius
   `$radius-3xl` (16), overflow hidden, 1px `$border-default`, background `$highlight-subtle`.
   The image is a `::before` layer (cover, centred, from the CSS variable
   `--openui-visual-card-image` set from `toCssUrl(bgImageSrc)`), a `::after` gradient overlay
   `linear-gradient(180deg, rgb(0 0 0 / 12%) 0%, rgb(0 0 0 / 56%) 100%)`. Clickable: pointer,
   `$shadow-s`, border `$border-interactive`; hover scales the image layer to 1.04 (0.25s) and the
   card to 0.995 with no shadow.
2. Top row: padding `$space-m` (12), min-height 24, space-between; tag slot on the left (tag
   restyled to black-40% background, white text, `blur(2px)`), a `ChevronRight` 16 in a black-40%
   rounded (`$radius-s`) chip on the right when clickable. Tags use `size sm`, variant default
   `neutral` (`genui-lib/cardTagUtils.tsx:9-25`).
3. Bottom panel: `margin: auto 12px 12px 12px` (pushed to the bottom), padding `$space-s` vertical
   and `$space-s-m` horizontal, background `$foreground`, 1px `$border-default`, radius `$radius-l`
   (10). Rendered only when `body` exists.
4. `aria-label` is `bgImageAlt` when there is an image. Without an image the card shows the
   `$highlight-subtle` background and the gradient.
5. Action context: `{itemIndex, itemId, itemTag (tag.text), itemBody (body.value), itemBodySubtext
   (body.subtext), itemBgImageSrc, itemBgImageAlt}`; label is body value, or tag text, or id, or
   "Visual card {i+1}" (`index.tsx:35-55`).

## 24. Shared card-block layout (all five blocks)

`components/_shared/cards/CardBlockLayout.tsx`, `smallCardBlockUtils.ts`, `smallCardBlock.scss`,
`mediumCardBlock.scss`.

| Block | size class | maxPerRow | Carousel item width |
| --- | --- | --- | --- |
| SnippetCardBlock | small | 2 | 17.5rem (15rem below 30rem container) |
| OverviewCardBlock | small | 3 | 15rem (12.5rem below 30rem) |
| ContextCardBlock | small | 3 | 17.5rem (15rem below 30rem) |
| CompositeCardBlock | medium | 2 | 20rem (17.5rem below 30rem) |
| VisualCardBlock | medium | 3 | 20rem (17.5rem below 30rem) |

Grid:
- Items are split into rows by `getRowConfiguration(n, maxPerRow)` (`smallCardBlockUtils.ts:7-33`):
  n <= 0 none; n = 1 `[1]`; maxPerRow 2: pairs, a lone last card if n is odd; maxPerRow 3: if
  n % 3 == 0, all rows of 3; if n % 3 == 2, rows of 3 with one row of 2 inserted at index
  `ceil(rows/2)`; if n % 3 == 1, `floor((n-4)/3)` rows of 3 followed by `[2, 2]` (so no orphan).
  Each row is a CSS grid with equal columns (`repeat(k, minmax(0, 1fr))`), `align-items: stretch`.
- Gap: CSS variable `--openui-small-card-gap` / `--openui-medium-card-gap`, default `$space-m`
  (12px). The `gap` prop overrides it; a number means px, a string is passed as a CSS length
  (`CardBlockLayout.tsx:55-59`). The gap is the same between rows and columns.
- Cards fill their cell (stretch), so a row's cards share a height.
- `responsive` (default true) adds container-query rules (based on the BLOCK's own width, not
  the window): under 48rem (768px) rows dissolve and the grid becomes 2 columns; under 30rem
  (480px) 1 column. With an odd count and responsive, under 48rem the last card spans both
  columns (`smallCardBlock.scss:81-100`). `responsive: false` keeps the row configuration at every width.

Carousel:
- `layout: "carousel"` (not available for Snippet: schema allows only `grid`). A horizontally
  scrolling strip (scrollbars hidden), track `display: flex`, gap = the gap variable, padding
  `$space-2xs` (4px) top and bottom, `width: max-content`; items `flex-shrink: 0` at the widths in the
  table. `responsive` only narrows the item width below 30rem.
- Edge fade: when the strip can scroll, a mask-image gradient fades the overflowing edge(s) over
  `$space-3xl` (48px): left edge when `scrollLeft > 0`, right edge when
  `ceil(scrollLeft) + offsetWidth < scrollWidth`; both together fade both edges
  (`useCarouselMask`, `smallCardBlockUtils.ts:43-80`).
- No arrows, dots, snap or autoplay were found in the layout; navigation is scroll/drag/trackpad.

Keyboard: clickable cards are `role="button"` with `tabIndex 0`; Enter or Space activate
(`cardKeyDownHandler`, `CardBlockLayout.tsx:130-136`). Non-clickable cards have no role or tabindex.

## 25. How `action` fires (all five blocks)

- The block's `action` is an `actionPropSchema` value (an `ActionPlan` object with `steps`, or the
  legacy `{type, params}` shape) set once on the BLOCK, not per item.
- Clickable only when `Boolean(props.action) && !isStreaming`; while the response streams the
  cards are static (no role, no hover, no chevron).
- On click: `triggerAction(label, formName, withItemContext(action, itemContext))`
  (`genui-lib/*/index.tsx`). `withItemContext` (`genui-lib/cardActionUtils.ts:43-78`) drops
  undefined context keys, then:
  - action undefined/null: returns `{type: ContinueConversation, params: context}`.
  - an `ActionPlan` (`steps` array): returns a copy where every `ToAssistant` step has the string
    `"Selected item: " + JSON.stringify(context)` appended to its `context` (joined by a newline to
    an existing string, or JSON-stringified object); other steps are untouched. An empty context
    leaves the plan unchanged.
  - legacy object: `{type: legacy.type ?? ContinueConversation, params: {...legacy.params, url?,
    context?, ...itemContext}}`; the item context wins on key clashes.
- `formName` comes from `useFormName()`, so a card inside a Form carries that form name.
- Per-item context keys per block: sections 19, 21, 22, 23.

## 26. Cross-cutting: Markdown inside existing components

Found by grepping `InlineMarkdownRenderer` and `MarkDownRenderer` over `components/` and
`genui-lib/` (`*.tsx`), excluding the two renderers themselves.

| Component | Renderer | Text props | Cite |
| --- | --- | --- | --- |
| TextBlock (base of IconText, ImageText, ImageTextLarge) | Inline | `primary`, `secondary`, `tertiary` | `components/TextBlock/TextBlock.tsx:81,87,90,93` |
| InlineHeader | Inline | `heading`, `description` | `components/InlineHeader/InlineHeader.tsx:17,22` |
| EntityList | Inline | each row's `left` and `right` | `components/EntityList/EntityList.tsx:35,44` |
| OptionCards | Inline | item `title`, `subtitle` | `components/OptionCards/OptionCards.tsx:106,110` |
| ContextCardBlock | Inline | item `body` (the `title` string is NOT markdown) | `components/ContextCardBlock/ContextCardBlock.tsx:73` |
| TextContent | full Markdown (`MarkDownRenderer` with gfm, math, breaks) | `textMarkdown` | `components/TextContentWrapper/TextContentWrapper.tsx:24-45` |
| MarkDownRenderer (genui) | full Markdown, no plugins | `textMarkdown` | section 14 |
| Callout | full Markdown | `description` | `genui-lib/Callout/index.tsx:46` |
| Steps | full Markdown | each step `details` | `genui-lib/Steps/index.tsx:33` |
| ToolCallTimeline, AgentInterface/Thread | full Markdown | chat/tool UI only, out of scope | `components/ToolCall/ToolCallTimeline.tsx:77`, `components/AgentInterface/Thread.tsx:246` |

Traced per genui component (all paths under `genui-lib/<Name>/index.tsx`):
- `Text`: `TextBlockView variant = subtext ? "text-subtext" : "text"`, `primary={value}`,
  `secondary={subtext}`, `type={variant}`, `size`, `align="left"` (`Text/index.tsx:15-25`).
  `TextBlock` renders `primary` and `secondary` through `InlineMarkdownRenderer`
  (`components/TextBlock/TextBlock.tsx:127,133,136`): plugins remarkCitations, remarkBreaks
  (`breaks:false`), remarkGfm (`singleTilde:false`); block elements flattened. So `**bold**`, `*em*`,
  `` `code` ``, links, `~~del~~` work in Text value and subtext.
- `BoldText`: same `TextBlockView`, variant `highlight-text-number-subtext` (has subtext) /
  `highlight-number` (variant number) / `highlight-text` (`BoldText/index.tsx:8-12`); same inline
  path. `getMetricSubtextTone` only tints a `+`/`-` leading subtext (`Text/index.tsx:6-13`).
- `TextContent`: `<div style> <TextContentWrapper textMarkdown={String(text)} /></div>`
  (`TextContent/index.tsx:29-33`): FULL Markdown via `TextContentWrapper` with remarkGfm
  (`singleTilde:false`), remarkMath (`singleDollarTextMath:false`), remarkBreaks (`breaks:true`),
  remarkCitations, lazy rehype-katex (`TextContentWrapper.tsx:24-45`). Size maps to
  `--openui-text-body-{sm,default,lg,sm-heavy,lg-heavy}` by overriding `--openui-text-body-default`
  on the wrapper div (`:6-28`).
- `InlineHeader`: `heading` and `description` both inline markdown
  (`components/InlineHeader/InlineHeader.tsx:14,19`); renders nothing if both empty (`:8`).
- `CardHeader`: `<OpenUICardHeader title subtitle>` (`CardHeader/index.tsx:10`); `title`/`subtitle`
  are `ReactNode` placed verbatim (`components/CardHeader/CardHeader.tsx:92-101`) so they are
  PLAIN TEXT, no markdown. `subtitle` row is omitted when empty.
- `Card`: no text; a container `OpenUICard` with flex props only (`Card/index.tsx:35-51`).
- `ListBlock`: items' `title` (`String(...)`), `subtitle`, `image`, `actionLabel`, `action` passed
  to `components/ListItem`, which renders `title` and `subtitle` as plain `ReactNode` in
  `.openui-list-item-title/-subtitle` (`components/ListItem/ListItem.tsx:80-81`): PLAIN TEXT, no
  markdown. `ListItem` genui is a schema stub (`component: () => null`). Click calls
  `triggerAction(title, undefined, action)`; right-side `ChevronRight` 16 px when an action exists
  (`ListBlock/index.tsx:33-45`).
- `EntityList`: each row's `left` and `right` through `InlineMarkdownRenderer` (header, body and
  footer rows alike) (`components/EntityList/EntityList.tsx:24,33`); `size small` hides header and
  footer (`:42`).
- `OptionCards`: item `title` and `subtitle` through `InlineMarkdownRenderer`
  (`components/OptionCards/OptionCards.tsx:72,76`).
- `ContextCardBlock`: `body` inline markdown, `title` plain (see the table above).
- Rule of thumb: inline markdown = Text, BoldText, InlineHeader, EntityList, OptionCards,
  ContextCard body, and the heading slots of IconText/ImageText/ImageTextLarge (via TextBlock);
  full markdown = TextContent, MarkDownRenderer, Callout description, Steps details; plain = CardHeader,
  ListBlock/ListItem, ContextCard title.
- `TextBlock` is also used by `IconText`, `ImageText`, `ImageTextLarge` (`grep` hit those three), so
  Snippet, Overview and Composite card heading slots inherit inline Markdown through them.

## 27. Theme tokens

Source of truth: `@openuidev/react-components/dist/components/ThemeProvider/defaultTheme.mjs`
(JS objects `defaultLightTheme` / `defaultDarkTheme`) and the compiled CSS-variable mirror
`openui-defaults.scss` (`:root` lines 3-247, `:root:not([data-openui-theme="light"])` dark under
`prefers-color-scheme: dark` at line 248, `:root[data-openui-theme="dark"]` at line 494).

### 27.1 Mode switching
- Attribute `data-openui-theme` on `<html>` with values `light` / `dark` (`THEME_MODE_ATTRIBUTE`,
  `useThemeModePreference.mjs:14`). Preference is `light | dark | system`, saved in localStorage key
  `openui-theme-mode`; "system" removes the attribute and follows `prefers-color-scheme` (lines
  7-36). So: no attribute follows the OS, an explicit attribute wins. `ThemeProvider` also sets
  `data-openui-theme` on its own style node (`ThemeProvider.mjs:127`).
- Charts and Markdown read `useTheme().mode` to choose the highlighter style (section 14, item 3) and dark
  modifiers (`MarkDownRenderer.tsx:47`, `InlineMarkdownRenderer.tsx:24`).

### 27.2 Colour roles, light (values from `openui-defaults.scss:3-130`)
All `oklch(L C H / alpha)`; neutral hue 89.876 only where listed, otherwise the neutral swatch is
grey (chroma 0).

| Token | Light | Dark |
| --- | --- | --- |
| background | oklch(0.97 0 89.876) | oklch(0.145 0 0) |
| foreground (card surface) | oklch(0.994 0 89.876) | oklch(0.205 0 0) |
| popover-background | oklch(0.994 0 89.876) | oklch(0.205 0 0) |
| sunk-light / sunk / sunk-deep | oklch(0.097 0 0 / .02, .04, .08) | oklch(0.994 0 89.876 / .02, .04, .08) |
| elevated-light / elevated / strong / intense | 0.097 0 0 at .04 .08 .16 .32 | 0.994 0 89.876 at .04 .08 .16 .32 |
| highlight-subtle / highlight / strong / intense | 0.097 0 0 at .02 .04 .08 .32 | 0.994 0 89.876 at .02 .04 .08 .30 |
| overlay | oklch(0 0 0 / .4) | oklch(0 0 0 / .6) |
| inverted-background | oklch(0.097 0 0) | oklch(0.994 0 89.876) |
| info / success / alert / danger / purple / pink background | .12 alpha of blue-500, green-600 .12, yellow-500 .16, red-600 .12, purple .12, pink .12 | same values as light |
| text-neutral-primary | oklch(0.097 0 0) | oklch(0.985 0 89.876) |
| text-neutral-secondary | primary at .6 alpha | primary at .6 alpha |
| text-neutral-tertiary | primary at .2 alpha | primary at .2 alpha |
| text-brand / interactive-accent-default | oklch(0.546 0.215 262.881) | same |
| text-accent-primary (text on brand) | oklch(0.994 0 89.876) | same |
| text-success-primary | oklch(0.448 0.108 151.328) | oklch(0.871 0.136 154.449) |
| text-alert-primary | oklch(0.476 0.103 61.907) | oklch(0.905 0.166 98.111) |
| text-danger-primary | oklch(0.505 0.19 27.518) | oklch(0.808 0.103 19.571) |
| text-info-primary (links) | oklch(0.424 0.181 265.638) | oklch(0.809 0.096 251.813) |
| text-white / text-black | oklch(1 0 89.876) / oklch(0 0 0) | same |
| border-default | oklch(0.097 0 0 / .06) | oklch(0.994 0 89.876 / .06) |
| border-interactive | 0.097 0 0 at .12 | 0.994 0 89.876 at .12 |
| border-interactive-emphasis | 0.097 0 0 at .30 | 0.994 0 89.876 at .40 |
| border-interactive-selected | oklch(0.097 0 0) | oklch(0.985 0 89.876) |
| border-accent / emphasis | brand at .08 / .30 | brand at .20 / .40 |

Accent derivations (`defaultTheme.mjs`): brand swatch blue-600 (base shade 600); `accent-hover`
= brand at .8 alpha; `accent-disabled` = .4; destructive accent = red-600. Dark-mode shadows are
stronger (below). Dark values not copied above (info/alert/danger backgrounds, destructive
tokens) are unchanged from light in the grep of lines 494-640. I then read `openui-defaults.scss`
lines 640-737: they contain ONLY the typography custom properties and the six shadows of the dark
block (the shadows are the "dark" row of 27.5), so the dark block holds no further colour tokens beyond what is in the table. Dark
`text-pink/purple` use swatch 300 (`defaultTheme.mjs` createColorTheme, read earlier); the
`*-inverted` success/alert/danger/info tokens are identical in both modes.
Not read in this pass: `border-info/alert/success/danger` and chat tokens (outside the 640-737
range and not in the earlier filtered grep); not needed for the 27 components.

### 27.3 Chart palette
- No chart palette is defined in either theme (section 0.2). OCEAN_DEFAULT is the working palette
  for all charts under the built-in themes. `CHART_PALETTE_KEYS` (from `react-components/theme`)
  is the list of keys a custom theme may override (`react-components/dist/components/ThemeProvider/
  types.mjs:10-19`): `defaultChartPalette, barChartPalette, lineChartPalette, areaChartPalette,
  pieChartPalette, radarChartPalette, radialChartPalette, horizontalBarChartPalette`. OCEAN_DEFAULT
  exact values (already in 0.2): `#0D47A1 #1565C0 #1976D2 #1E88E5 #2196F3 #42A5F5 #64B5F6 #90CAF9
  #BBDEFB #E3F2FD #EFF8FF` (`Charts/utils/paletteUtils.ts:15-27`). Note scatter has no key.
- Dark mode does not switch chart colours (same palette, same `$foreground` swatch rings).

### 27.4 Typography tokens (identical light and dark except the variation axis)
Font family Inter (`"Inter", sans-serif`) for body, heading, label and numbers; code
`"SFMono-Regular", Menlo, monospace`. Sizes: 2xs 10, xs 12, sm 14, md 16, lg 18, xl 20, 2xl 24,
3xl 28, 4xl 32, 5xl 36 px. Weights: regular 400, medium 560, bold 600, heavy 700. Variation axis
`wght` regular 440 (light) / 420 (dark), medium 560. Line heights: body 1.5, heading 1.25, heading
large 1.1, label 1.25, code 1.5. Letter spacing normal -0.01em, tight -0.1px, tighter -0.2px.

Composite text tokens (`font: weight size/line-height family` and letter-spacing -0.01em unless
noted):
- body xs 12, sm 14, default 16, lg 18 at weight 400 and 1.5; heavy at 560.
- heading xs 600 16/1.25, sm 600 18/1.25, md 600 24/1.1, lg 600 28/1.1 (-0.1px), xl 700 32/1.1 (-0.1px).
- label xs 12, sm 14, default 16, lg 18 at 400 / 1.25; heavy 560.
- numbers xs 12, sm 14, default 16, lg 18 at 400 / 1.5; heavy 560; numbers heading sm 600 18/1.25,
  md 600 24/1.1, lg 600 28/1.1, xl 600 32/1.1.
- code sm 400 12/1.5 and default 400 14/1.5; heavy 700; letter spacing 0.
- The scss mixin `typography($font-name, $font-variant)` (`cssUtils.scss:320-325`) sets `font`,
  `letter-spacing` and `font-variation-settings` from the `$typography` map (`cssUtils.scss:263+`).
  Mapping (variant -> token): body `default`=body-default, `heavy`=body-default-heavy, `small`=body-sm,
  `small-heavy`=body-sm-heavy, `large`=body-lg, `large-heavy`=body-lg-heavy, `link` and `medium`
  = body-default (regular); label `default`/`medium`=label-default, `heavy`/`medium-heavy`=
  label-default-heavy, `large`=label-lg, `large-heavy`=label-lg-heavy, `small`=label-sm,
  `small-heavy`=label-sm-heavy, `extra-small` and `2-extra-small`=label-xs (`-heavy` likewise);
  heading `xl,large,medium,small,extra-small` = heading-xl,lg,md,sm,xs; number `large`=numbers-lg,
  `large-heavy`, `heavy`=numbers-default-heavy, `default`, `small`=numbers-sm, `small-heavy`,
  `extra-small`=numbers-xs (`-heavy`). Heavy variants take variation axis `medium` (560), others
  `regular`. Code variants (map lines after 303) were not read; use the code tokens above.

### 27.5 Spacing, radii, shadows
- Spacing (px): 000 0, 3xs 2, 2xs 4, xs 6, s 8, s-m 10, m 12, m-l 16, l 18, xl 24, 2xl 36, 3xl 48
  (base 2, multipliers 0 1 2 3 4 5 6 8 9 12 18 24, `defaultTheme.mjs` layoutTheme).
- Radii (px): none 0, 3xs 1, 2xs 2, xs 4, s 6, m 8, l 10, xl 12, 2xl 14, 3xl 16, 4xl 20, 5xl 24, 6xl
  28, 7xl 32, 8xl 40, 9xl 48, full 9999 (base 2, multipliers 0 .5 1 2 3 4 5 6 7 8 10 12 14 16 20 24).
- Shadows light: s `0 1px 3px -2px oklch(0 0 0/.02), 0 2px 5px -2px oklch(0 0 0/.04)`;
  m `0 4px 6px -2px /.025, 0 2px 2px -2px /.05`; l `0 4px 4px -2px /.05, 0 4px 8px -2px /.04`;
  xl `0 8px 16px -4px /.08, 0 16px 32px -6px /.12`; 2xl `0 12px 24px -6px /.12, 0 24px 48px -8px
  /.16`; 3xl `0 16px 32px -8px /.16, 0 32px 64px -12px /.22`.
- Shadows dark: s `.06 / .10`; m `.08 / .12`; l `.12 / .10`; xl `.16 / .20`; 2xl `.20 / .24`;
  3xl `.24 / .28` (same offsets and blur as light).

## 28. "Not determined" tally (after follow-up pass)

Closed in the follow-up: markdown paths (26), DatePicker serialisation, rules and colours (15),
dark tokens and `CHART_PALETTE_KEYS` (27.2, 27.3), card Button bubbling (23.2 item 5),
HorizontalBarChart geometry (5), condensed x-axis (1.1), radar labels (4), typography mixin (27.4).

Still not determined:
1. HorizontalBarChart: value-axis ticks, crosshair, category-label font and truncation, scrollbar
   (`HorizontalBarChartImpl.tsx`, `HorizontalBarSeries.tsx`, orchestrator, scss not read).
2. `labelWrap.ts` (word-break and ellipsis rules used by 1.1 and 4).
3. react-day-picker keyboard map: from documented defaults, source in `node_modules/react-day-picker`
   not opened; and how react-day-picker treats a string `selected` value.
4. Keyboard bubbling from a focused child to a clickable card (`cardKeyDownHandler` target check).
5. Dark `border-info/alert/success/danger` and chat tokens; code variants of the typography map.
6. CodeBlock internals (skipped by request, already built).
7. `library.json` argument defaults and the docs `.mdx` examples: no `.mdx` file exists under
   `tools/export-library/node_modules/@openuidev` or the repo (find to depth 6), so per-component
   "Examples" lines were NOT added. The M4 clone has the docs under `docs/` upstream only if cloned
   there; not searched in this pass.
8. Bar-chart click action wiring (wrapper passes no `onClick`).
