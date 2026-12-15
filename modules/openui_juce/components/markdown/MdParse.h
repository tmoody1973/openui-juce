#pragma once

#include <juce_core/juce_core.h>

#include <vector>

// Markdown parser for MarkDownRenderer, TextContent and InlineMarkdownRenderer (Milestone 5, Track 2, MOO-950).
// Pure data in, pure data out: no GUI code, no JUCE text layout. Later tasks lay the result out with AttributedString.
//
// It never throws, on any input, including every prefix of a document (OpenUI Lang streams text in a character at a time).
// A construct that is still open shows as plain text until it closes: an unclosed code fence, a table with no delimiter row,
// a link with no `)`, an unclosed emphasis or code span, an unclosed `$$`. It then becomes the construct when the closing
// character arrives. Behaviour per profile: docs/plans/research/m5-reference-behaviour.md sections 14 and 14.1.

namespace openui::render::markdown
{
    enum class MdProfile
    {
        commonMark,  // MarkDownRenderer: CommonMark only, no GFM, a single newline is a soft break (a space)
        textContent, // TextContent: GFM (tables, `~~`, autolinks), single newline is a line break, `$$` math kept as source
        inlineOnly   // InlineMarkdownRenderer: GFM and citations, headings/lists/quotes flattened into inline runs
    };

    /** A text inline may hold '\n', which is a line break; a soft break in commonMark is already a space. */
    struct MdInline
    {
        // Scoped (MdInline::Kind::text): the brief's plain enum would clash with the `text` member below.
        enum class Kind { text, emphasis, strong, code, link, strike, math, citation } kind = Kind::text;

        // text, code, math: the characters. link: unused (see children). citation: the written form, "[1][2]".
        juce::String text;
        // link: the destination (an image `![alt](src)` is a link with the alt text as children). citation: "1,2".
        juce::String href;
        // emphasis, strong, strike, link: the inline content.
        std::vector<MdInline> children;
    };

    /** list: `children` are the items, each a `paragraph` block whose `inlines` are the item text and whose `children`
        are blocks nested under it (a sub-list, a code block). `level` is the first number of an ordered list.
        quote: `children` are the blocks inside. heading: `level` 1 to 6. codeBlock: `language` and `source`.
        table: `rows[0]` is the header row, each row is a vector of cells, each cell a vector of inlines; every row
        has as many cells as the header. */
    struct MdBlock
    {
        enum Kind { paragraph, heading, list, quote, codeBlock, rule, table } kind = paragraph;

        int level = 0;
        bool ordered = false;
        bool task = false;    // a GFM task list item (`- [ ] x`): `checked` says whether the box is ticked
        bool checked = false;
        juce::String language, source;
        std::vector<MdInline> inlines;
        std::vector<MdBlock> children;
        std::vector<std::vector<std::vector<MdInline>>> rows;
    };

    std::vector<MdBlock> parseMarkdown (const juce::String& markdown, MdProfile profile) noexcept;
}
