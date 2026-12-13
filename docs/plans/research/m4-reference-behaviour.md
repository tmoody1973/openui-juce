# Milestone 4 reference behaviour (OpenUI React UI 0.20.3)

Research only. Source of truth for how the 28 Milestone 4 components behave in the reference React implementation. Where something was not found, it says "not found". Nothing here was guessed; items marked "to verify" were inferred from code that was read but not run.

## 0. Provenance

- Upstream repo: https://github.com/thesysdev/openui, shallow-cloned at tag `@openuidev/react-ui@0.20.3`, commit `f44b643b9fdbe3fa0a725a97e5f0012ebb9d5f1d` (Thu Dec 3 17:45:18 2026 +0530). `packages/react-ui/package.json` version 0.20.3. This is the pinned tag, not `main`.
- Paths below are relative to `packages/react-ui/src/` unless prefixed. `genui-lib/<C>/{index.tsx,schema.ts}` is the thin `defineComponent` wrapper; the visual implementation is in `components/<C>/`; tokens are in `openui-defaults.scss` and `cssUtils.scss`. Line numbers are from the 0.20.3 files.
- Local signatures: `/Users/tarikmoody/Projects/openui-juce/vendor/openui-react-ui-0.20.3/library.json` (key `components`).
- Does `library.json` match upstream 0.20.3? YES, exactly. Upstream has 86 `defineComponent` names; 4 are chat-library-only (`FollowUpItem`, `SectionBlock`, `FollowUpBlock`, `SectionItem`; see `genui-lib/openuiChatLibrary.tsx`). The remaining 82 equal the 82 in `library.json` (`BarChart`/`LineChart`/`AreaChart` are the exposed names of the `*Condensed` files). Registered in `genui-lib/openuiLibrary.tsx` via `createLibrary`.
- PR thesysdev/openui #1385 ("react-ui: rework the genui component library and system prompt", head branch `genui-components`): via `gh api`, state `open`, `merged=false`, `merged_at=null`, `closed_at=null`, as of 2026-12-12. NOT merged. The 82-component set is therefore still the current target.
- Not read: the 54 components outside M4 scope, chat-library components, MarkDownRenderer internals (only its call sites), `docs/` blog/demo `.tsx` pages. The `benchmarks/samples/*.oui` files use an older call shape (for example `Table(cols, rows)`, `Tag("In stock", "check", ...)`) that does NOT match the 0.20.3 signatures; do not use them as examples.

## 0.1 Cross-cutting runtime semantics (needed by several components)

- `useStateField(name, value)` (`packages/react-lang/src/hooks/useStateField.ts` L8-23 -> `packages/lang-core/src/runtime/state-field.ts` L11-39):
  - If the prop value is a reactive assign (`$var` bound to a prop declared `reactive(...)`) and a store exists: `isReactive: true`, `value = store.get($var)`, `setValue(v)` writes through to the `$var`.
  - Otherwise `isReactive: false`, `value = fieldGetter(name) ?? bindingValue` (a form field named after the prop, else the literal prop value), `setValue` writes a form field named after the prop (`setFieldValue(formName, undefined, name, v)`).
  - Consequence: a LITERAL `true` for `Modal.open` renders open at first, and closing writes a local field "open"; a `$var` gives true two-way binding.
- `setFieldValue(formName, componentType, name, value)` (`packages/react-lang/src/hooks/useOpenUIState.ts` ~L282-300) stores `{value, componentType}` under `name` (top level) or inside the form object `formName`; `getFieldValue` unwraps `.value`.
- `triggerAction(userMessage, formName?, action?)` (same file L321-440): with an `ActionPlan` it runs `steps` in order: `Run` (mutation: evaluate args, `fireMutation`, HALT the plan if it fails; query: invalidate), `ToAssistant` (-> onAction `continue_conversation`, `humanFriendlyMessage = step.message`), `OpenUrl`, custom action, `Set` (evaluate and `store.set`), `Reset` (restore declared default, pristine). With no action: onAction `continue_conversation` with `humanFriendlyMessage = userMessage` and the form payload.
- `actionPropSchema = action()` (`genui-lib/Action/schema.ts`): any prop typed this way accepts `@ToAssistant(..)`, `@OpenUrl(..)`, `@Set`, `@Reset`, `@Run`, or `Action([..])`.
- Markdown: Callout/Steps `description`/`details` go through `MarkDownRenderer`; Text/BoldText/EntityList cells go through `components/InlineMarkdownRenderer.tsx` (inline only; L17-62; empty content -> null).
- Theme tokens: spacing 3xs=2, 2xs=4, xs=6, s=8, m=12, l=18, xl=24, 2xl=36, 3xl=48 px. Body font xs12/sm14/default16/lg18 (heavy weight 560, line-height 1.5); label xs12/sm14/default16/lg18 (lh 1.25); heading xs16(600)/sm18/md24/lg28/xl32(700); code sm12/default14 mono (`openui-defaults.scss`, `cssUtils.scss` L263-318 typography map).
- Icon (`genui-lib/Icon`, `components/_shared/icons/IconWrapper.tsx`): lucide icon by kebab-case `name` (schema `components/_shared/icons/schema.ts` L12-22: `name` first, `category?` second, positional order is load-bearing). Load is async; unknown name falls back to the category's representative icon (`categoryFallbacks.ts`, e.g. finance -> `dollar-sign`, people -> `users`, charts -> `chart-line`, security -> `shield`, shapes -> `circle`, home -> `house`); if none resolves nothing renders. Default render size 14 (`IconWrapper.tsx` L74). `IconTag` returns null when `icon?.name` is empty.

## 1. Text and BoldText

Files: `genui-lib/Text/index.tsx` (L9-17 `getMetricSubtextTone`), `genui-lib/BoldText/index.tsx`, `components/TextBlock/TextBlock.tsx`, `components/TextBlock/textBlock.scss` L3-310.
Signature: `Text|BoldText(variant?: "text"|"number", value, subtext?, subtextVariant?: "text"|"number"|"metric", size?: "xs"|"sm"|"md"|"lg")`.

1. Structure: flex column, gap 2px, align-items start, left aligned. Primary line = `value`, optional secondary line = `subtext`. Text maps to TextBlockView variant `text-subtext` if `subtext` present else `text`. BoldText maps to `highlight-text-number-subtext` if subtext, else `highlight-number` if variant `number`, else `highlight-text`. Sizes (Text, `text` type): xs body-small (14), sm body-default (16), md default, lg body-large (18); `number` type uses the tabular `number-*` typographies. With subtext: primary same sizes, gap 0, secondary body-small (xs, sm) or body-default (md, lg). BoldText uses the heavy variants (xs small-heavy, sm/md heavy, lg large-heavy).
2. Interaction: none.
3. State: none. Metric tone: `subtextVariant == "metric"` and subtext starting with `+` -> positive (success colour); starting with `-` -> negative (danger colour); anything else -> no tone. Note the sign test is on the string's first character.
4. Defaults: `variant` text, `subtextVariant` text, `size` sm. Content goes through InlineMarkdownRenderer (bold/italic/links/code); block markdown is flattened. Empty string renders nothing. Note both are documented as "inline building blocks used INSIDE card items, not directly in a Card/Stack" (`prompt-options/index.ts` L122), but the renderer places no such restriction.
5. Examples (`genui-lib/prompt-options/index.ts`, `openuiExamples`, Example 5 L48-78):
```
kpi1rhs = BoldText("number", "$48,200", "+8.1%", "metric")
kpi3rhs = BoldText("number", "1.8%", "-0.3%", "metric")
p1footer = { price: BoldText("text", "$29.00"), button: p1btn }
```
From the chat examples (same file, `openuiChatExamples` Example 4, L352): `t1body = Text("text", "Heavy analog synths and brass over a fast disco groove.", "Retro Electro-Disco")`.

## 2. CodeBlock

Files: `genui-lib/CodeBlock`, `components/CodeBlock/CodeBlock.tsx` L1-47, `codeBlock.scss`. Signature: `CodeBlock(language: string, codeString: string)`, both required.

1. Structure: react-syntax-highlighter (Prism) with the `vscDarkPlus` theme, ALWAYS dark regardless of app theme. Border radius 0.5rem, margin 0. A copy IconButton sits absolute top/right 0.5rem, opacity 0 until the wrapper is hovered (0.2s fade).
2. Interaction: click copies `codeString` to the clipboard; icon swaps to CheckCheck with aria label "Copied to clipboard" for 1000 ms (L19-23), then reverts.
3. State: local copied flag only.
4. Defaults: no defaults; both args required. Unknown `language` falls through to Prism's plain rendering (to verify; library behaviour, not read).
5. Examples: not found (no CodeBlock example in `openuiExamples`, `openuiChatExamples`, or `docs/content/docs/openui-lang/*.mdx`).

## 3. Card

Files: `genui-lib/Card/index.tsx` L9-59, `schema.ts`; `components/Card/Card.tsx`, `card.scss`.
Signature: `Card(children[], variant?: "card"|"sunk"|"clear", direction?: "row"|"column", gap?: "none"|"xs"|"s"|"m"|"l"|"xl"|"2xl", align?: "start"|"center"|"end"|"stretch"|"baseline", justify?: "start"|"center"|"end"|"between"|"around"|"evenly", wrap?: boolean)`. Child union in `library.json`: the content components plus Tabs, Carousel, Stack.

1. Structure: always width 100%, `flex:1; min-width:0`. Flex container; defaults direction column, gap m, align stretch, justify start. CSS: base gap xl, border 1px transparent. `card` variant: no background, no padding, no shadow. `clear`: padding 0 18px, radius-3xl, transparent. `sunk`: padding 18px, background `$sunk`, 1px default border, shadow-m, radius-3xl.
2. Interaction: none.
3. State: none.
4. Defaults: variant `card`. Note the schema-level gap default is `m` but the SCSS base gap is xl; the inline `gap` style from props wins when set (to verify which applies when `gap` is omitted: read only `card.scss`, not the final computed result).
5. Examples: `root = Card([...])` appears only in the chat library (`prompt-options/index.ts` chat Example 1 L139: `root = Card([header, intro, highlights, statsHeader, statsCards, sectionsBlock, actionBtns], [src1, src2])`, a chat-library Card with a `sources` second argument that is NOT in the 0.20.3 standard `Card` signature). Standard-library usage: `docs/content/docs/openui-lang/patterns.mdx` and `evolution-guide.mdx` L49:
```
kpi = Card([TextContent("Total", "small"), TextContent("" + @Sum(data.rows.revenue), "large-heavy")])
```

## 4. Callout

Files: `genui-lib/Callout/index.tsx` L11-51, `schema.ts`; `components/Callout/Callout.tsx`, `callout.scss`.
Signature: `Callout(variant: "info"|"warning"|"error"|"success"|"neutral", title, description, visible?: $binding<boolean>)`.

1. Structure: flex column, padding 0 14px, 2px left border coloured by variant, title in body heavy coloured, description (markdown via MarkDownRenderer) in body default. SURPRISE: variant `error` is mapped to the `warning` styling (variantMap L35-41); unknown variants fall back to `info`.
2. Interaction: none (no close button).
3. State: `useStateField("visible", props.visible)`. `hasVisibleBinding = field.isReactive`. Visible = binding ? (`value === true || "true"`) : always true. When bound AND visible, a 3000 ms timer sets `$visible = false` (L25-31) and the component renders `duration={3000}` -> CSS fade-out (0.4s ease-in, delay 3000ms, max-height collapse). When not visible it renders null. A bound variable whose value is undefined/false is hidden. Without a binding, no timer, no auto-dismiss, always shown.
4. Defaults: `visible` omitted -> always visible, never dismissed.
5. Examples (official):
- `openuiLibrary.tsx` prompt notes: `Callout("success", "Saved", "Done.", $showSuccess)` with `@Set($showSuccess, true)`, "auto-dismiss 3s"; `result.status == "error" ? Callout("error", "Failed", result.error) : null`.
- `docs/content/docs/openui-lang/queries-mutations.mdx` L88-89:
```
createError = createResult.status == "error" ? Callout("error", "Failed", createResult.error) : null
createDone = createResult.status == "success" ? Callout("success", "Created", "Ticket added.") : null
```
- `docs/content/docs/openui-lang/reactive-state.mdx` L84-90:
```
$showHelp = false
helpBtn = Button("Help", @Set($showHelp, true))
help = $showHelp ? Callout("info", "Tip", "Pick a range to update the chart.") : null
root = Stack([helpBtn, help])
```
- `prompt-options/index.ts` Example 4 L45: `reactContent = [TextContent("React is a library by Meta for building UIs."), Callout("info", "Note", "React uses JSX syntax.")]`
- `docs/content/docs/openui-lang/actions.mdx` L316: `status = approveOrder.status == "success" ? Callout("success", "Approved", "The order is approved.") : null`

## 5. TextCallout

Files: `genui-lib/TextCallout`, `components/TextCallout`. Signature: `TextCallout(variant?: "neutral"|"info"|"warning"|"success"|"danger", title?, description?)`.

1. Structure: full-width row, padding 0 16px, 2px left border coloured by variant, title body heavy, description body default. Plain text only (no markdown). No icon.
2. Interaction: none. 3. State: none.
4. Defaults: variant neutral; title and description both optional (both missing -> an empty bordered strip; to verify, not run).
5. Example (not in `openuiExamples`): `benchmarks/samples/chart-with-data.oui` L7 (older-syntax file, but the call shape matches): `metricDelta = TextCallout("success", "Up 8.4%", "Compared to the previous 6 months")`; `pricing-page.oui` L33: `entNote = TextCallout("neutral", "Need procurement support?", "We can provide security docs, vendor onboarding, and custom terms.")`.

## 6. Tag and TagBlock

Files: `genui-lib/Tag`, `components/Tag/Tag.tsx`, `tag.scss`; `genui-lib/TagBlock`, `components/TagBlock`.
Signatures: `Tag(text, icon?: Icon, size?: "sm"|"md"|"lg", variant?: "neutral"|"info"|"success"|"warning"|"danger")`; `TagBlock(tags: string[], size?: "sm"|"md"|"lg")`.

1. Structure (Tag): inline pill. Heights sm 24 / md 32 / lg 36 px; padding sm 4/6, md 6/8, lg 8/12; radius s (sm, md) or m (lg); label-small font; icon 14px stroke width 2.5 to the left of the text; text ellipsis, no wrap; neutral background `$sunk`; other variants use the info/success/alert/danger background+text token pairs. TagBlock: flex wrap, gap 8px, max-width 100%; each tag is a neutral Tag; `asArray(props.tags)` so a scalar becomes one tag.
2. Interaction: none (not clickable). 3. State: none.
4. Defaults: size md, variant neutral. `icon` is an `Icon(...)` reference; with `null` no icon.
5. Examples: `openuiLibrary.tsx` notes: `Tag(item.status, null, "sm", item.status == "open" ? "success" : "danger")`; color-mapped `Tag(value, null, "sm", value == "high" ? "danger" : value == "medium" ? "warning" : "neutral")`. `docs/content/docs/openui-lang/functions.mdx` L113: `priorityTags = @Each(tickets.rows, "t", Tag(t.priority, null, "sm"))`. With icon (chat library): `lm1tag = Tag("Must-See", lm1tagIcon, "sm", "info")` / `lm1tagIcon = Icon("star", "shapes")` (`prompt-options/index.ts` L165-166). TagBlock: `t1tags = TagBlock(["2026 Film Hit", "Peak Party"])` (L353; chat Example 4). Rule text (chat rules L401): "TagBlock takes plain strings — keep it to at most 3 tags."

## 7. IconText

Files: `genui-lib/IconText`, `components/IconText/IconText.tsx`, `iconText.scss`; `components/IconTag/IconTag.tsx`, `iconTag.scss`.
Signature: `IconText(icon: Icon, iconVariant?: "neutral"|"info"|"success"|"warning"|"danger"|"inverted"|"filled"|"soft", iconSize?: "xs"|"s"|"m"|"l"|"xl"|"sm"|"md"|"lg", title, subtitle?, bold?: boolean, layout?: "horizontal"|"vertical")`.

1. Structure: flex, gap 12px. Horizontal: icon tag beside text, icon margin-top 2px, text size xs, primary line body small-heavy, content padding-top 2px not applicable (that is ImageText). Vertical: column, align start, text size sm. `bold` false -> TextBlockView `text-subtext`; true -> `highlight-text-number-subtext`. Icon tag: IconTag fixed size `l` = 36x36 px, radius-m, glyph 16px. IconTag variants: neutral (bg `$highlight`), info, success, warning(alert), danger, inverted (inverted bg, `$background` glyph). `filled`/`soft` normalise to neutral.
2. Interaction: none. 3. State: none.
4. Defaults: iconVariant neutral, bold false, layout horizontal. `iconSize` is in the schema but IS NOT passed to the component: size is always `l`. SURPRISE: the renderer reads `props.icon.props` directly, so a missing icon reference would throw (guard recommended).
5. Examples: `prompt-options/index.ts` Example 5 L54-55:
```
kpi1lhs = IconText(kpi1icon, "neutral", "m", "Revenue", "Month to date", false, "horizontal")
kpi1icon = Icon("circle-dollar-sign", "finance")
```
and L68: `p1header = IconText(p1icon, "neutral", "m", "Widget Pro", "Best seller", true, "horizontal")`; vertical: chat Example 1 L149 `ov1top = IconText(ov1icon, "neutral", "m", "Annual Visitors", "2024 arrivals", false, "vertical")`.

## 8. ListBlock and ListItem

Files: `genui-lib/ListBlock/index.tsx` L11-57, `genui-lib/ListItem/index.tsx`, `components/ListBlock`, `components/ListItem`, `listItem.scss`.
Signatures: `ListBlock(items: ListItem[], variant?: "number"|"image", size?: "default"|"small")`; `ListItem(title, subtitle?, image?: {src, alt}, actionLabel?, action?: ActionExpression)`.

1. Structure: vertical list, block gap 18 (small 12). `listHasSubtitle` = any item has a subtitle; if so each indicator is 40x40, radius-m, `$sunk` background; otherwise 24x24, radius s (small size: 36/20). `number` variant shows index+1 in the indicator (label typography). `image` variant shows an `<img>` 40x40, object-fit cover, only when the item's `image` has `src` or `alt` AND the block variant is `image`. Title/subtitle body default (small -> body small); item gap 12 (small s-m). The `ListItem` component itself renders null (data holder only).
2. Interaction: only when `action` is set -> `triggerAction(title, undefined, action)` (the event label is the item title). Clickable rows show a ChevronRight (16px) and the `actionLabel` text if given; row has `role=button`, `tabIndex 0`, NO Enter/Space key handler in the code read. Clickable rows: border-bottom 1px default (last child none), padding-bottom 12; hover scales the indicator to 1.1 and sets background `$highlight-strong`. Non-clickable items have no divider and no chevron.
3. State: none (stateless).
4. Defaults: variant number, size default. Missing image in image variant -> no image rendered (indicator still shown at its size, to verify).
5. Examples: `prompt-options/index.ts` chat Example 1 L187-190:
```
springList = ListBlock([sp1, sp2, sp3], "number")
sp1 = ListItem("Cherry blossoms at Parc de Sceaux", "March – May", null, null, @ToAssistant("Tell me about cherry blossom season in Paris"))
```
Chat rule L382: "give each ListItem an action (5th argument) to make it clickable — without one the item is plain text." Standard library note: "ListBlock is a numbered or image list of ListItem references. An action on ListItem is optional." (`openuiLibrary.tsx`).

## 9. EntityList

Files: `genui-lib/EntityList`, `components/EntityList`.
Signature: `EntityList(rows?: {left, right, rightVariant?: "text"|"number"}[], size?: "small"|"default", header?: {left,right,rightVariant?}, footer?: {left,right,rightVariant?})`.

1. Structure: rows flex space-between, padding 12px 0, border-bottom 1px default (last none). Each cell flex 1, max-width 50%; the right cell is right-aligned. Left: body default; right: body heavy (`number` -> number heavy). Header row: secondary text colour. Footer: right cell large-heavy. `small` size: body-small / small-heavy. Cells use InlineMarkdownRenderer.
2. Interaction: none. 3. State: none.
4. Defaults: rows `[]`, size `default`, rightVariant text. The schema `.refine` rejects `size="small"` combined with header/footer ("EntityList size=\"small\" does not support header or footer."); the component also ignores header/footer unless size is `default`.
5. Examples: `openuiLibrary.tsx` note: "EntityList is a compact two-column list of { left, right } rows (e.g. name / value). size='default' also supports a header and footer row; size='small' does not." Chat Example 2 L261-264:
```
supportList = EntityList([sup1, sup2, sup3], "small")
sup1 = { left: "Avg. Resolution Time", right: "4h 12m", rightVariant: "text" }
sup2 = { left: "First Contact Resolution", right: "78.4%", rightVariant: "number" }
```
Header/footer example: not found.

## 10. Table and Col

Files: `genui-lib/Table/index.tsx` L24-130, `schema.ts`; `components/Table/Table.tsx`, `table.scss`.
Signatures: `Table(columns: Col[])`; `Col(label: string, data: any, type?: "string"|"number"|"action")`.

1. Structure: COLUMN-oriented. Each `Col.data` is an array (scalar -> wrapped to a 1-element array via `asArray`); cells may be primitives or component nodes (`renderNode`). `rowCount` = max length across columns; shorter columns yield empty cells (`String(cell ?? "")`). Look: container 1px default border, radius-2xl, overflow auto; cell padding 12px, no wrap; header = body-small, secondary colour, bottom border; even rows background `$highlight-subtle`; rows have a border-bottom. When content is wider than the container the wrapper scrolls horizontally with left/right IconButtons that snap column by column; `width: max-content` when scrollable else 100%.
2. Interaction: NO sorting (sorting is done in OpenUI Lang with `@Sort`). `Col.type` ("string"/"number"/"action") is NEVER read by the renderer: it is ignored; "action" does nothing. Buttons in cells work only because cells can be component nodes (for example `@Each(rows, "t", Button(...))`). Client-side pagination: `DEFAULT_PAGE_SIZE = 10`, local React state `page`; prev/next IconButtons plus a "n / total" label (right-aligned, 13px, #6b7280) appear only when total pages > 1.
3. State: local `page` only. While `useIsQueryLoading()` is true and `rowCount == 0` it renders a TableSkeleton (5 rows, minimum 3 columns).
4. Defaults/malformed: columns that are null or have no props are filtered; no columns -> returns null; ragged arrays -> empty cells (no error); `type` default unused.
5. Examples: `prompt-options/index.ts` Example 1 L8-15 (verbatim):
```
root = Stack([title, tbl])
title = TextContent("Top Languages", "large-heavy")
tbl = Table([Col("Language", langs), Col("Users (M)", users), Col("Year", years)])
langs = ["Python", "JavaScript", "Java", "TypeScript", "Go"]
users = [15.7, 14.2, 12.1, 8.5, 5.2]
years = [1991, 1995, 1995, 2012, 2009]
```
With type and per-cell components: chat Example 2 L246-247 `colChannel = Col("Channel", channels, "string")`, `colLeads = Col("Leads", [4210, 3180, 2050, 1120, 1290, 820], "number")`. Component cells/actions (`docs/content/docs/openui-lang/patterns.mdx` L51-55):
```
tbl = Table([
  Col("Title", tickets.rows.title),
  Col("Priority", @Each(tickets.rows, "t", Tag(t.priority, null, "sm", t.priority == "high" ? "danger" : "neutral"))),
  Col("Edit", @Each(tickets.rows, "t", Button("Edit", Action([@Set($editId, t.id), @Set($editTitle, t.title), @Set($editPriority, t.priority), @Set($showEdit, true)]), "secondary", "normal", "small")))
])
```
Sortable/searchable notes (`openuiLibrary.tsx`): `sorted = @Sort(data.rows, $sortField, "desc")`; `filtered = @Filter(data.rows, "title", "contains", $search)`; empty state `@Count(data.rows) > 0 ? Table([...]) : TextContent("No data yet")`. `patterns.mdx` L21-22: `tbl = Table([Col("Name", sorted.name), Col("Stars", sorted.stars, "number"), Col("Forks", sorted.forks, "number")])`, `emptyState = @Count(filtered) > 0 ? tbl : TextContent("No results match your search.")`. Chat rule L408: "Table is column-oriented: each Col holds its own data array of plain strings or numbers (never components), and every column's array must have the same length."

## 11. EditableTable

Files: `genui-lib/EditableTable/index.tsx`, `schema.ts`; `components/EditableTable/EditableTable.tsx`, `base/components/*`, `base/hooks/useEditableCellKeyboard.ts`.
Signature: `EditableTable(name?: string, columns?: {type: "text"|"number"|"date-single"|"select"|"url", key?: string, header?: string, width?: number, options?: {value,label}[]}[], data?: {id: string, values: (string|number)[]}[])`.

1. Structure: spreadsheet grid. Column default width 120. Header cells carry a per-type icon (Link/CalendarDays/List/Type). Wrapper `tabIndex 0`; scroll buttons appear on overflow. Values are positional: `values[i]` belongs to `columns[i]`; missing positional values -> undefined cell. A "changes bar" at the bottom renders only when the number of changed cells > 0: "{n} changes made", a Reset button (restores the baseline snapshot), and a "Save Changes" button.
2. Interaction: click selects a cell; a second click, Enter, F2, or typing a printable character (which replaces content) enters edit mode. Enter saves and moves down; Tab / Shift-Tab saves and moves right/left; Escape cancels; arrow keys navigate when selected; blur commits; clicking outside the table deselects. Number cell: `parseFloat`, NaN -> 0. URL cell renders a safe link (`target=_blank`), and a warning icon with tooltip "This might not be a valid URL" when it fails the `isValidUrl` regex. Select cell opens a Select popup; choosing an option saves immediately; placeholder "Select an option". date-single uses a DatePicker and saves the ISO string (`date.toISOString()`) on pick. NO row add and NO row delete.
3. State: `tableName = props.name` (default ""). Initial rows = `getFieldValue(tableName, tableName) || props.data`; local `tableData`; a baseline snapshot map is taken once streaming ends; `changedCellCount` = cells differing from the baseline (by row id/column key). Save: `setFieldValue(tableName, "EditableTable", tableName, fromRows(tableData))` (stores an array of `{id, values[]}` as a form field named by `name`), THEN `triggerAction("Save Changes", tableName)`, then resets the changed-count and baseline. So edits are stored ONLY on Save (not per keystroke) and the "Save Changes" event is the host's signal. Prompt note: "Edited data is submitted when the user clicks Save Changes." and "EditableTable requires the consuming app to persist edits" (`openuiExamples` rules L126).
4. Defaults: name "", columns []/data [] (renders an empty grid), key default "default", header default "".
5. Example (verbatim, `prompt-options/index.ts` Example 6 L80-91):
```
root = Stack([tableHeader, editTable, formHeader, prefsForm])
tableHeader = InlineHeader("Team Roster", "Click a cell to edit")
editTable = EditableTable("roster", [colName, colRole, colStart], [row1, row2])
colName = { type: "text", key: "name", header: "Name" }
colRole = { type: "select", key: "role", header: "Role", options: [roleEng, roleDesign] }
roleEng = { value: "eng", label: "Engineering" }
roleDesign = { value: "design", label: "Design" }
colStart = { type: "date-single", key: "start", header: "Start Date" }
row1 = { id: "1", values: ["Alex Kim", "eng", "2024-01-15"] }
row2 = { id: "2", values: ["Jamie Lee", "design", "2024-03-02"] }
```
(the remaining lines of that example are a Form/OptionCards/Chips and are outside M4).

## 12. Tabs and TabItem

Files: `genui-lib/Tabs/index.tsx` L33-96, `schema.ts`; `components/Tabs/Tabs.tsx`, `tabs.scss`; tests `genui-lib/Tabs/__tests__/Tabs.test.tsx`.
Signatures: `Tabs(items: TabItem[])`; `TabItem(value: string, trigger: string, content[])`.

1. Structure: Radix Tabs, variant "clear". Tab list: 18px gap, 1.5px animated underline indicator (0.25s), 1px bottom border, horizontally scrollable with chevron IconButtons (+-120px) and click-centering; trigger padding 8px 0, active label heavy; panel padding 2px 0, inner column gap 18px; tabs container gap 18px. Renders null if there are no items; items with `value == null` are dropped.
2. Interaction: click, plus Radix arrow-key navigation with automatic activation. Clicking marks `userHasInteracted` (disables auto-follow).
3. State: active tab is local state, not a `$variable` (no binding). Default active = first item (set in an effect when none is active). SURPRISE (tests L61-80): WHILE STREAMING and before any click, the active tab AUTO-FOLLOWS whichever tab's serialised content grew most recently (L47-70). A full-program render, or a stream delivering every tab in one chunk, selects the first tab. After streaming ends, growth in another tab (for example a Query resolving) does NOT change the selection.
4. Defaults: first tab; empty items -> nothing rendered.
5. Examples: `prompt-options/index.ts` Example 4 L38-46 (verbatim):
```
root = Stack([title, tabs])
title = TextContent("React vs Vue", "large-heavy")
tabs = Tabs([tabReact, tabVue])
tabReact = TabItem("react", "React", reactContent)
tabVue = TabItem("vue", "Vue", vueContent)
reactContent = [TextContent("React is a library by Meta for building UIs."), Callout("info", "Note", "React uses JSX syntax.")]
vueContent = [TextContent("Vue is a progressive framework by Evan You."), Callout("success", "Tip", "Vue has a gentle learning curve.")]
```
`docs/content/docs/openui-lang/patterns.mdx` L120-140 (tabs sharing one `$days` variable): `tabs = Tabs([overviewTab, endpointsTab])` with `overviewTab = TabItem("overview", "Overview", [LineChart(...)])`.

## 13. Accordion and AccordionItem

Files: `genui-lib/Accordion/index.tsx` L28-67; `components/Accordion`; tests `genui-lib/Accordion/__tests__/Accordion.test.tsx`, `Accordion.ssr.test.tsx`.
Signatures: `Accordion(items: AccordionItem[])`; `AccordionItem(value, trigger, content[])`.

1. Structure: Radix `type="single" collapsible`, variant "clear" (default): no border/padding; trigger padding 18px 0 (first item top 0); each item border-bottom 1px default (last none); chevron rotates 180deg (300ms); content slide animation 300ms cubic-bezier(.87,0,.13,1); content wrapper gap 18px, bottom padding 18px. Renders null when there are no items.
2. Interaction: click/Enter/Space on the trigger toggles. Single open at a time; clicking the open item collapses it (so zero open is allowed). NOT multiple.
3. State: local, no `$variable`. SURPRISE: auto-open: the FIRST item opens on initial mount (also on a static mount, `Accordion.ssr.test.tsx` L20); then, as items stream in, the NEWEST item opens each time the item count grows, and stays open while its value streams, until the user interacts (L39-47; tests L43-57).
4. Defaults: as above; empty -> nothing.
5. Examples: standard library: not found. Chat library only: `SectionBlock`/`SectionItem` (a different component). Chat rule L404: "Accordion is for supplementary or FAQ content only ... 3-5 items max, and always the last component in its section or card."

## 14. Steps and StepsItem

Files: `genui-lib/Steps/index.tsx` L19-50; `components/Steps`.
Signatures: `Steps(items: StepsItem[])`; `StepsItem(title: string, details: string)`.

1. Structure: numbered vertical timeline, number = index+1. 24px circle badge (1px default border, elevated background, label-small), a 1px vertical connector (bg `$sunk`) from each badge to the next (hidden on the last), content `margin-bottom 18px` (last 0). Title is plain text in the `title` typography, secondary colour; `details` renders through MarkDownRenderer when a string, else `renderNode`. Container `min-width: 280px`, `width: 100%`.
2. Interaction: none. 3. State: none.
4. Defaults: none; both args required strings.
5. Examples: not found for Steps in `openuiExamples`, docs mdx or benchmarks. (Library note only: "Steps is for ordered sequential processes only", chat rule L402.)

## 15. Carousel

Files: `genui-lib/Carousel/index.tsx` L21-45; `components/Carousel/Carousel.tsx`, `carousel.scss`.
Signature: `Carousel(children: Content[][], variant?: "card"|"sunk")` (array of arrays: each inner array is ONE slide).

1. Structure: horizontal scroller, 12px gap, `scroll-snap-type: x mandatory`, hidden scrollbar. Slide = fixed 280px wide (248px when the viewport is under 400px), padding 12, radius-2xl, 1px default border, background `$foreground` (`sunk` variant: `$highlight-subtle`), column layout with gap 12. Edge masks: 40px gradient fade on whichever side can still scroll.
2. Interaction: prev/next IconButtons (small, square, secondary) appear ONLY when scrollable in that direction (isPrev/NextVisible), at left/right -12px, vertically centred. Paging: `itemsToScroll = 1`: finds the first item whose left >= container left, moves +-1 item, `scrollTo({left: offsetLeft, behavior: "smooth"})`. Native touch/wheel scrolling works too. No autoplay, no dots, no keyboard handlers.
3. State: scroll position only (DOM), no binding.
4. Defaults: variant card. A slide that is a bare item (not an array) is not valid by the schema.
5. Examples: `openuiChatAdditionalRules` L385-386 (verbatim): "Carousel takes an array of slides, where each slide is an array of content: carousel = Carousel([[t1, img1], [t2, img2]])" and "IMPORTANT: Every slide in a Carousel must use the same component structure in the same order — e.g. all slides: [title, image, description, tags]." No full program found.

## 16. Modal

Files: `genui-lib/Modal/index.tsx` L9-36, `schema.ts`; `components/Modal/Modal.tsx`, `Modal.scss`.
Signature: `Modal(title: string, open?: $binding<boolean>, children[], size?: "sm"|"md"|"lg")`.

1. Structure: React portal to `document.body`; fixed overlay (z-index 9999) and content (z-index 10000), centred; widths sm 400 / md 560 / lg 720 px (max 90vw), max-height 85vh, radius 12; header (padding 12, title in an `<h2>` body-heavy, 28px close button with X icon 18); body padding 12, gap 12, scrolls; fade-in 0.15s; focuses the content on open; `role="dialog"`, `aria-modal`.
2. Interaction: close via X button, overlay click, or Escape (document keydown). All call `field.setValue(false)`.
3. State: `useStateField("open", props.open)`; `isOpen = value === true || "true"`. With `$showEdit` bound (reactive), closing writes `$showEdit = false` and an `@Set($showEdit, true)` opens it. With a LITERAL (non-reactive) `true`/`false` the initial value is honoured but close only sets a local form field named "open" (see 0.1). With no `open` arg at all, value is undefined -> never opens. Children are rendered only inside the open portal.
4. Defaults: size md; open undefined -> closed.
5. Examples: `docs/content/docs/openui-lang/patterns.mdx` L62: `editModal = Modal("Edit Ticket", $showEdit, [editForm])` inside `root = Stack([CardHeader("Tickets"), createForm, tbl, editModal])`, opened by `Button("Edit", Action([... @Set($showEdit, true)]))` and closed by `cancelBtn = Button("Cancel", Action([@Set($showEdit, false)]), "secondary")`. `$showEdit = false` is the declaration above (lines before L40). `openuiLibrary.tsx` note: `Modal("Title", $showModal, [content])` ($showModal boolean; X/Escape auto-closes; put a Form with its own buttons inside).

## 17. Image

Files: `genui-lib/Image`, `components/Image/Image.tsx`, `image.scss`. Signature: `Image(alt: string, src?: string)` (note: alt FIRST).

1. Structure: Radix AspectRatio, default 3:2; scale "fill" -> `object-fit: cover`, 100% width/height; radius-m, 1px default border, background `$foreground`.
2. Interaction: none. 3. State: none (internal load-error handling only).
4. Defaults: `src || ""`: no src -> an `<img>` with empty src; on error it gets `visibility:hidden` but the aspect box remains (so an empty bordered 3:2 box shows).
5. Examples: not found (no program uses `Image(`). Rule: chat rule L394 "Argument-order trap: Image takes alt FIRST, while ImageBlock, ImageText, and ImageTextLarge take src FIRST". Rule L124: "Image URLs must be real ... never invent or template an image URL."

## 18. ImageBlock

Files: `genui-lib/ImageBlock`, `components/ImageBlock/ImageBlock.tsx`, `imageBlock.scss`. Signature: `ImageBlock(src: string, alt?: string)`.

1. Structure: wrapper `flex: 1 1 0`, min and max height 240px, padding 16/20, radius-2xl; a blurred, scaled copy of the image as backdrop (::before, opacity 0.2, blur 12px, size 150%); the real `<img>` is height 100%, cover, 4px solid default border, radius-l. A 24px spinner shows until load. The "mobile" container breakpoint (`useResponsiveContainer`) switches to auto height, full width, radius-2xl.
2. Interaction: none. 3. State: loaded/error flags only.
4. Defaults: returns null if `!src`; on error the wrapper becomes `visibility:hidden`.
5. Examples: not found.

## 19. ImageGallery

Files: `genui-lib/ImageGallery`, `components/ImageGallery/ImageGallery.tsx`, `GalleryModal.tsx`, `imageGallery.scss`. Signature: `ImageGallery(images: {src, alt?, details?}[])`.

1. Structure: `MAX_GRID_IMAGES = 5`. Layout by count: 1 single; 2 double (2 columns); 3 triple (2 columns x 2 rows, the first spans both rows); 4 quad (4x2 grid areas `img1 img1 img2 img2 / img1 img1 img3 img4`); 5 or more: 2fr 1fr 1fr, 2 rows, first spans. Grid gap 8px, max-height 376px, hover scales an image 1.05 (0.3s). If more than 5 images, only the first 5 are shown plus a "Show All" small primary button at the bottom-right (5px offset).
2. Interaction: clicking any grid image sets the selected index and opens `GalleryModal` (portal, "All Photos" heading, X close, large preview of the selected image with contain fit, a thumbnail strip 116px tall with thumbnails min-width 174px, active one border and opacity 1 vs 0.6, left/right chevron buttons scroll 28% of the strip width, thumbnails are `role=button` and select on Enter/Space; modal about 720x640 max; Escape or mousedown outside closes; body scroll is locked). "Show All" opens the same modal.
3. State: local selected index and open flag; not bindable.
4. Defaults: returns null for an empty or non-array `images`. `alt` fallback `Gallery image N`. `details` is accepted by the schema but NEVER displayed (a CSS rule `.openui-gallery__modal-details` exists with no element).
5. Examples: not found in the standard-library examples; `benchmarks/samples/e-commerce-product.oui` L8 uses `gallery = ImageGallery(galleryImages)` (older file, call shape matches). Rule: "Every image slot ... requires a REAL URL" (chat rule L392).

## 20. ImageText

Files: `genui-lib/ImageText/index.tsx` (L9-21), `schema.ts`; `components/ImageText/ImageText.tsx` (L20-52), `imageText.scss`. Signature: `ImageText(src: string, alt?: string, title: string, subtitle?: string, bold?: boolean, layout?: "horizontal"|"vertical", imageSize?: number)` (src FIRST).

1. Structure: flex, gap 12. The image box is square: `imageSize` if given, else 40px in horizontal layout, else the stylesheet default (calc(36 + 4) = 40px, radius-m, `$sunk` background, `object-fit: cover`, no shrink). Horizontal: row, centre-aligned, primary line body small-heavy, text padding-top 2px, TextBlockView size `xs`. Vertical: column, left aligned, size `sm`. Text via TextBlockView `text-subtext` (bold false) or `highlight-text-number-subtext` (bold true).
2. Interaction: none. 3. State: none.
4. Defaults: bold false, layout horizontal; `alt` falls back to `title` (L25). No load-error handling (broken image shows the browser's broken icon).
5. Examples: none with the exact component; only the rule text (chat rules L392, L394, L398: inline building block used inside card items).

## 21. ImageTextLarge

Files: `genui-lib/ImageTextLarge/index.tsx` (L9-18), `schema.ts`; `components/ImageTextLarge/ImageTextLarge.tsx` (L14-34), `imageTextLarge.scss`. Signature: `ImageTextLarge(src, alt?, title, subtitle?, bold?)` (src FIRST).

1. Structure: full-width column, gap 12. Banner image wrap: width 100%, min-height 60, max-height 180, radius-m, `$sunk` background; the image is `display:block`, width 100%, height 180px, `object-fit: cover`. Below it the text via TextBlockView variant `highlight-text`, size `sm`.
2. Interaction: none. 3. State: none.
4. Defaults: `alt` falls back to `title`. SURPRISE: `bold` is in the schema (default false) but the renderer does NOT pass it and the component has no `bold` prop: the title is always highlighted (bold) and the arg is a no-op. The component description string: "A full-width banner image above a bold title and optional subtitle."
5. Examples: none (rule text only).

## 22. Features that look like interaction but are not

- Table `Col` third argument (type): ignored by the renderer.
- IconText `iconSize`: ignored.
- ImageTextLarge `bold`: ignored.
- ImageGallery `details`: not shown.
- Callout `error` variant uses the warning colours.
- ListItem row has `role=button` but no key handler (keyboard Enter/Space not wired in the code read).

## 23. Summary of examples coverage

Official, verbatim examples found: Text/BoldText, IconText, Tag, TagBlock, Table/Col, EditableTable, Tabs/TabItem, Callout, Modal, ListBlock/ListItem, EntityList (all quoted above). Not found: CodeBlock, TextCallout (only older-syntax benchmark samples), Card (standard library), Accordion, Steps, Carousel (rule text only), Image, ImageBlock, ImageGallery (benchmark sample only), ImageText, ImageTextLarge.
