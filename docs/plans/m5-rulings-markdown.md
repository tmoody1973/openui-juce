# Milestone 5 rulings: Markdown (Track 2, MOO-950)

## Ruling M1: citation syntax (Task 2.1)

**Decided.** Research 14.1 names `remarkCitations` but gives no syntax, so the shipped source was read
(`tools/export-library/node_modules/@openuidev/react-ui/dist/InlineMarkdownRenderer-CBhXvmdk.cjs`, regex
`(\[\d+\]\s*)+`). A run of `[n]` with optional whitespace becomes one `citation` inline: `text` is the trimmed run
("[1][2]"), `href` holds the numbers ("1,2"). Applied in textContent and inlineOnly (research 14.2 lists it for TextContent);
commonMark leaves `[1]` as text. A half-written `[1` stays text. Cost if wrong: TextContent would show a citation chip where the
reference shows plain text.

## Ruling M2: MdInline::Kind is a scoped enum

**Decided.** The brief's `enum Kind { text, ... }` cannot compile beside the member `juce::String text`. `MdInline::Kind` is an
`enum class`, so callers write `MdInline::Kind::text`. `MdBlock::Kind` stays a plain enum as briefed.

## Ruling M3: smaller choices

- Images `![alt](src)` have no kind in the interface: they parse as a `link` whose children are the alt text.
- An unclosed code fence turns it and everything after it, in the same container, into one plain-text paragraph.
- List items are `paragraph` blocks: `inlines` is the item text, `children` the blocks nested under it.
- Link destinations longer than 2048 characters, or spanning a line, stay plain text (bounds the scan).
- inlineOnly joins flattened pieces with one space; fences, tables, rules and block quotes stay blocks (research 14.1 strips
  only p, h1-h6, ul, ol, li). A task item flattens to its marker as text (`[ ] ` or `[x] `).
- GFM task list items (`- [ ] a`, `- [x] a`) parse under textContent and inlineOnly into a list item with `task` and `checked`.
  The marker needs `]`, a space and some text, so a half-typed `- [` or `- [ ]` stays plain.
- GFM autolinks cover `http(s)://`, `www.` (href `http://` + text) and email addresses (href `mailto:`), only at a word
  boundary and only once whole (`www.` alone, `me@example` stay plain).
- Emphasis and `~~` strike use the CommonMark delimiter-stack algorithm (flanking rules, rule of three, `openers_bottom`),
  so `**a *b***` and `*a **b***` nest. Nesting past the inline depth cap stays literal.
- Block math: `$$` alone on a line opens it and the next `$$` alone line closes it, across blank lines (textContent only).
  Open, the rest of the document shows as plain text.
- Not implemented: raw HTML, reference links, lazy continuation of block quotes.

## Ruling M4: layout cache key and line boxes (Task 2.2)

**Decided.** The cache key is (serialised block content, width). The profile is not part of it: a profile changes how text is
parsed, never how a given block tree is laid out. The theme is not part of the key either; instead `setTokens` with a different
`Tokens` object, and `dropThemeCache`, empty the whole cache. Entries of blocks no longer in the document are dropped on every
`setContent`, so a streamed document does not grow the cache with every prefix. Cost if wrong: none visible; an extra component
(say a font scale) would need adding to the key.

JUCE adds `setLineSpacing` between lines only, so a one-line block would be its natural height (about 19 px), not the CSS line
box (24 px). `addText` moves the first line down by half the difference and grows the block by all of it, so a one-line item,
paragraph or heading is 24 px high. Block heights are whole pixels, rounded per text block, so margins add up exactly.
Colours come from `theme::Tokens` passed to `MdLayout::setTokens`; under a host look that is not an OpenUILookAndFeel the
caller passes `themeOf (*this)`, which is the light tokens.

## Ruling M5: fix round 1 of Task 2.2 (interface and look choices)

**Decided.**
- Line boxes follow research 14: body, list item and table cell 24 px (1.5), heading 20 px (1.25), block quote 26 px (1.625, and
  everything inside a quote inherits it). This supersedes the "everything is 24 px" line in Ruling M4.
- Inks come from the view: `setTokens (tokens, ink, secondaryInk)`. The view resolves the body ink from the host look's text colour
  and the secondary ink with `theme::secondaryInkOf (*this)` in paint(); a change of tokens, ink or secondary ink empties the cache.
  `setTokens (tokens)` is the OpenUI-look shortcut (`tokens.ink`, `tokens.secondaryInk`). Chip and quote-bar colours derive from the ink.
- Code blocks are reported by `codeBlocks()` as `{bounds, language ("text" when none), trimmed source}`; the layout reserves the height.
  `setPaintCodeBlocks (false)` skips the built-in painting for a view that overlays the M4 CodeBlock. The built-in text is clipped to
  the block's rect.
- Inline code is a chip: a thin space each side as the 2-4 px padding, radius 4, fill and 1 px border derived from the ink (alpha 0.08 and
  0.25), not the `sunk` token, so it follows a host look.
- Block quotes get curly quotes: an opening quote before the first child's text and a closing one after the last child's, when those are
  paragraphs or headings (the reference adds them with ::before and ::after).
- Cache widths: the current and the previous placed width are kept, everything else is evicted, so a resize drag is bounded and one step
  back is free.
- Weight: JUCE offers regular and bold (700) only. Headings (reference 600) and strong (560) both use bold; there is no intermediate
  weight to chase in snapshots.

## Ruling M6: MarkDownRenderer view (Task 2.3)

**Decided.**
- Colours come from one place. MdLayout never calls `themeOf`: every colour it bakes in (`link`, `border`, `hairline`, `display`,
  `codePlain`, `primary`, chip and quote-bar derivations) is read from the `Tokens` and the two inks the view passes to the 3-argument
  `setTokens`. The view resolves them in `paint()`, `lookAndFeelChanged()` and `parentHierarchyChanged()` (`themeOf (*this)`, the look's
  `Label::textColourId`, `secondaryInkOf (*this)`), and a different tokens object or ink empties the cache. So a `Panel::setTheme` or a
  look change rebuilds the laid-out runs, not only the next paint. No change to MdLayout was needed for the carried 2.2 note.
  Under a host look that is not an OpenUILookAndFeel, `themeOf` answers the light tokens (its documented contract): the body and
  secondary inks follow the host look, the structural colours (link, rules, code ground) stay the light tokens.
- `MdLayout::textColours()` (new, read-only) lists the colour of every cached text run, so a test reads the theme switch from the
  laid-out text. `MarkdownView` (in MdLayout.h) is the test seam, as `TableView` is for Table.
- Variants: `clear` paints nothing and has no padding; `card` fills the `field` token and `sunk` the `ground` token, both with padding 16
  and corner `radiusLarge` (the reference's 8 px is a CSS value; the theme owns corners). The reference's `$foreground` and `$sunk` have no
  exact token, so these two are the nearest surfaces; cost if wrong: a fill colour change in one function.
- Code blocks: the layout runs with `setPaintCodeBlocks (false)`. The view keeps one M4 CodeBlock child per entry of `codeBlocks()`,
  reused by index (never recreated by a re-parse), re-fed only when its language or source changed, and put on its rectangle.
  Extra children are destroyed when the document loses a block.
- Links: a click (mouse up without a drag) on a link rectangle runs `Runtime::trigger (href, form, ActionValue { OpenUrl (href) })`,
  the path a Button's OpenUrl action takes; the host sees an `open_url` event with `params.url`. The view opens nothing and does no
  scheme check; what to open is the host's decision.
- Host look (fix round 1): when no OpenUILookAndFeel is in force, the host owns every colour, so text stays readable on its fill.
  The fill comes from the host's own `ResizableWindow::backgroundColourId` (sunk is that colour, card is it nudged 8 percent toward
  the host's `Label::textColourId`). The layout gets a copy of the light tokens whose ground, field, ink, secondary ink, rules,
  quote bar and link are all derived from that host look (link from `HyperlinkButton::textColourId`). Under an OpenUI look nothing
  changes: the theme's field and ground, ink and link are used together. The one rule: fill, body ink, secondary ink, link and rules
  always come from the same look. Test `hostLookKeepsTextReadable` checks contrast of every text run on the fill (body ink 4.5 or
  more, every run 3 or more) for card and sunk under a dark host look.
- Clicks (fix round 1): `mouseMove` and `mouseUp` answer from the layout placed at this view's own width (`placedLayout()`), so a
  `getPreferredHeight` call at another width cannot leave stale link rectangles. `MarkdownView::linkBounds` exposes a link's
  rectangle so a test can send a real mouse up at it.
