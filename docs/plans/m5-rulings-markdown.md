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
  secondary inks follow the host look, the structural colours stay the light tokens (superseded by the pre-merge tidy: every colour the layout reads, including code ground and text and the task box, now derives from the host look; see Ruling M11).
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
- Theme switches (Task 2.4 fix round 1): the views do not call `MdLayout::dropThemeCache`. Each theme owns one static `Tokens` object
  and `MdLayout::setTokens` compares that pointer (and the two inks), so a switch empties the cache on the view's next `applyTokens`
  with no extra re-layout of the host. Test `themeSwitchReachesMarkdownColours` switches one panel light to dark to light and reads the
  ink and link colours of the same view.

## Ruling M7: blank lines in the retrofitted text components (Task 2.4 fix round 1)

**Decided by the controller.** There is no plain fallback. Every retrofitted component renders through Markdown whatever its newlines
(the earlier `plainBreaks` switch is deleted; a reply that streams in prefix by prefix stays in Markdown mode with one view instance, so
there is no flip when a prefix ends in "\n"). Reference: TextContentWrapper.tsx:56-74 (remark-gfm, remark-breaks); the old comment at
TextComponents.cpp "plain until Milestone 5" is gone.
- M3 test "Fix round 1: blank lines are measured and drawn" is updated, a ruled change and not a loosening. The old expectation counted
  every line break as a line (`1 + number of non-trailing newlines`). Markdown gives, and the test now expects, the minimum line counts
  `"a\n\nb" 2` (two paragraphs), `"\na" 1`, `"a\n" 1`, `"a\n\n\nb" 2`, `"a\r\nb" 2` (remark-breaks: a hard break), `"a\r\n\r\nb" 2`,
  `"a\n\n" 1` (old: 3, 2, 1, 4, 2, 3, 1). Kept: "arrives with its text" (the label holds the source) and "every glyph is drawn" (now counted
  from `MdTextView::plainText()`, since the label paints nothing under the view). Dropped: the `Label::paint` fitted-text box check (the
  label no longer paints). Added: the root covers the view's own height, and a blank edge adds no line.

## Ruling M8: Callout description and StepsItem details use the bare CommonMark profile (Task 2.4 fix round 1)

**Decided by the controller; source wins.** The reference renders both with the bare `MarkDownRenderer` (genui-lib/Callout/index.tsx:6,46;
genui-lib/Steps/index.tsx:6,33), not TextContent's GFM-plus-breaks wrapper. So `TextRun::useMarkdown` takes an `MdProfile`: `commonMark`
for those two, `textContent` for TextContent, `inlineOnly` for the inline components. A table, `~~x~~`, a task list and a single
newline (a soft break, not a hard one) stay literal text in Callout and Steps; test `commonMarkProfileInCalloutAndSteps` checks it
against a TextContent control. `InlineMarkdown` and `FullMarkdown` stay as thin views for the OptionCards pills and for tests.

## Ruling M9: what a screen reader reads (Task 2.4 fix round 1)

JUCE's `LabelAccessibilityHandler` reports `label.getText()` for both title and value (juce_Label.cpp:542), which is the Markdown source,
and R11 rule 3 (RenderedComponent.h:22-24) forbids a component setting its own accessible title (the reconciler does, every pass). So
`ToneLabel` returns its own handler while a view overlays it (`createAccessibilityHandler`), whose title and value are the plain text
(`MdTextView::plainText()`, set by `TextRun::setText`). The label keeps the source as its text, because the M3 tests and the layout
read it. No `setTitle` call remains. Offscreen there is no native window, so `Component::getAccessibilityHandler()` answers null
(juce_Component.cpp:3372); the test builds the handler through `createAccessibilityHandler()` directly and says so.

## Ruling M10: an unchanged update asks nobody to re-measure (Task 2.4 fix round 1)

Carried item 2 is finished in the hosts. `TextRun` carries a `dirty` flag set only when `setText` or `setStyle` changes something
(`setStyle` returns early for an equal style). `TextBlock::changed()` always re-lays itself out, but calls `invalidatePreferredSize()`
only when a run was dirty or the block's own geometry changed (content margins, which runs are present, bottom margin), so a card
family that moves its margins before calling `changed()` still invalidates.

The reconciler never calls `update()` for an identical re-parse (Reconciler.cpp:377), so an identical re-parse says nothing about the
guard. The test (`sizeNeutralUpdateDoesNotRelayoutTheRoot`) instead drives `update()` with a prop that does not affect size (Callout
variant, IconText icon and variant; ImageText src is not size-neutral, a new image asks to be measured again), checks that
`Reconciler::updates()` rose so `update()` really ran, and expects zero "my size changed" requests. The spy is on the root's
`onPreferredSizeChanged`, which the Panel only replaces at the end of a pass, so it sees the calls made during `update()`; root
re-layouts cannot, because the Panel ignores the handler mid-pass. A control grows the text so it wraps and expects more than 0. Shown
failing with the guard removed (mutation: one request on each of the three cases). The three cases cover Callout and IconText; the
plain text components share the same `TextBlock::changed()` but are not driven individually. The `sizeInvalidations()` seam and
`MdTextView::onContentChanged` are removed.

OptionCards: the link target (runtime and form) is refreshed on every `applyProps`, not only when the items change, in one place after
the pills are synced; a mouse-level test clicks a link inside a card (opens it, does not toggle) and off it (toggles), offscreen.

A Callout hidden by its bound `$show` measures 0, so showing or hiding it changes the height with the text unchanged. `CdCallout::update`
asks for a re-measure itself when `shown` changes (Track 2 review M-1). A visibility flag in the guard's key was tried and dropped:
it also fires once when the parent mounts the block, a false alarm on every first update.

## Ruling M11: the host look owns the code ground and the task box too (Track 2 review M-10, pre-merge tidy)

Under a host look (no OpenUILookAndFeel in force) `mdApplyTokens` now derives the four structural colours that Ruling M6 had left on
the light tokens: `display` (the code ground) is the host's window ground nudged 8 percent toward the body ink, `codePlain` is the body
ink, `primary` (the checked task box) is the host's `TextButton::buttonOnColourId`, and `onPrimary` is black or white, whichever reads
on it. `hostLookColoursCode` runs a fenced block under a light and a dark `LookAndFeel_V4` and checks the code text is the host ink
and reads on the host ground (4.5 : 1). It failed before the change (light host: contrast 1.29). The task box has no test seam; its
colours follow the same derivation.

## Ruling M12: streaming cost of one very long paragraph (Track 2 review M-9, fixed in the pre-merge tidy)

The first version of this ruling accepted the cost. The controller rejected that: streaming quality is a judged criterion. Fixed.

Cause (found with `sample` on the streaming test, then measured one call at a time). Parse is linear and small (0.6 ms at 6,000
characters). About 95 percent of each chunk was one call, `juce::TextLayout::createLayout`, shaping the whole paragraph again
(`MdLayout::heightFor` -> `place` -> `build` -> `addText` -> `ShapedText` / `Shaper::getChunksUpToNextSafeBreak`). One call over a single
string costs about 6 ms at 1,500 characters, 35 ms at 6,000 and 95 ms at 12,000 (Debug), so a streamed paragraph paid that again on every
chunk and the stream was quadratic. The per-width cache in `MdLayout` was already correct: the block text changes every chunk, so it
always missed.

Fix: `MdFlow.h` (`flowLayout`). Text of 1,200 characters or more (left to right, left justified, word wrapped) is cut into windows of
about 800 characters. Each window is laid out on its own; every line of it except the last is kept (the last line may end in a word the
window cut). The next window starts at the start of that dropped line. Greedy word wrap makes the kept lines identical to a one-shot
layout. A window that is not the final one does not change while text is appended, so its lines are cached (keyed on the window text,
fonts, colours, spacing and width); only the final window is laid out again per chunk. The composed `TextLayout` cannot set its own
width and height (`recalculateSize` is private, juce_TextLayout.cpp:525), so `flowLayout` returns them (the same union of line bounds)
and `MdLayout::Item::textWidth` carries the width to `naturalWidth()`. Anything else (short text, right to left, other justification) is
one `createLayout` call, as before.

Measured offscreen through `Panel` (push plus `flushForTesting` per chunk), Debug build, paragraph of n characters, last 150 characters
arriving one at a time. Before is the median and worst chunk with the windows switched off (mutation run, load average 27 to 30); after
is the fixed build (load average 23).

| Characters | Median chunk before | After | Worst chunk before | After |
| --- | --- | --- | --- | --- |
| 1,500 | 8.8 ms | 3.2 ms | 73 ms | 3.6 ms |
| 3,000 | 17.6 ms | 4.2 ms | 54 ms | 11.8 ms |
| 6,000 | 35.9 ms | 5.1 ms | 89 ms | 8.6 ms |

Median ratio 6,000 over 1,500: 4.07 before, 1.59 after (MarkDownRenderer); TextContent 1.53 after. The worst chunk at 6,000 is under
16 ms on a machine at load average 23. What remains of the growth is linear and small: the parse, and building the window keys.
Per-chunk cost before the fix was linear in the length of the paragraph (the whole-paragraph layout), so the stream was quadratic; it
is now flat to within 1.6x across a 4x longer paragraph, so the stream is close to linear. The earlier 11x worst-chunk figures at 3,000 and
6,000 characters were mostly load spikes on top of that linear growth.

Coalescing (reported, not changed): `Panel::push` parses synchronously on every call, but reconciling and layout (the expensive part,
`markDirty` then `handleAsyncUpdate` or the vblank) happen once per message-thread callback. Several chunks that arrive between two
callbacks therefore cost one layout, not several. The transport was not touched.

Tests (`MarkdownStreamingTests.cpp`, group "Markdown streaming"): `windowedLayoutEqualsOneShot` (line count, character ranges,
baselines, left edges, run ranges, glyph counts, height and width against a single `createLayout`, three lengths at three widths);
`shortAndRightToLeftTextIsOnePiece`; `streamingCostIsFlat` (median chunk at 6,000 characters under 3x the median at 1,500, for
MarkDownRenderer and TextContent; no wall-clock bound). The scaling test failed with the windows off (ratio 4.07) and passes with them.

Amendment (Track 2 re-review, fix round "seams"): the windows are stitched by line top (baseline minus ascent), not by baseline. The
line a window drops is cut at the window edge, so its ascent counts only the fonts before the cut; stitching on baselines left every later
line up to a few points too high when a taller font (inline code, a fallback glyph) sat after the cut. The equality claim above is now
tested over mono code, emoji and CJK spans and hard newlines around the cuts, at widths that really take the windowed path
(windowedLayoutEqualsOneShot, windowedLayoutEqualsOneShotAcrossSeams). The cache key carries the full font identity, and right to left
detection covers the presentation forms, supplementary right to left scripts and the bidi controls.
