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
