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
- inlineOnly joins flattened pieces with one space; fences, tables and rules stay blocks (research 14.1).
- Not implemented: task lists, raw HTML, reference links, lazy continuation of block quotes.
