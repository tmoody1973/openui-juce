#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// MARKDOWN (MOO-950): one parser for every component that shows Markdown, with three profiles that match the
// remark plugins of the pinned reference, @openuidev/react-ui 0.20.3:
//
//   profile      reference                                          used by
//   commonMark   MarkDownRenderer: react-markdown, no plugins        the MarkDownRenderer component
//   fullText     TextContentWrapper: remark-gfm (singleTilde false),  TextContent
//                remark-math (singleDollarTextMath false),
//                remark-breaks (breaks true)
//   inlineText   InlineMarkdownRenderer: remark-gfm (singleTilde      InlineHeader, OptionCard title and subtitle
//                false), remark-breaks (breaks false); p, h1-h6,
//                ul, ol and li render as fragments
//
// GFM adds tables, task items, ~~strikethrough~~ (two tildes only) and autolink literals (www., http://,
// https://). fullText adds `$$` math (inline `$$x$$` and a `$$` block) and makes every line ending a break.
// inlineText flattens the block structure into one paragraph; blocks are joined by a space, as the inline
// HTML of the reference collapses the line ending between two fragments.
//
// PREFIX-SAFE: any prefix of a document parses, and the parse does not throw. An inline construct that is
// not closed yet (`**bold`, `` `code ``, `[text](http://exa`, `$$x`) stays plain text until it closes, as
// CommonMark requires. A fence (``` or `$$`) that is not closed runs to the end of the text, as CommonMark
// requires, so code that streams in shows as code at once.
//
// Not supported: raw HTML (shown as text), footnotes, link reference definitions that span more than one line.

namespace openui::lang
{
    enum class MarkdownProfile { commonMark, fullText, inlineText };

    struct MdInline
    {
        enum class Kind { text, emphasis, strong, strike, code, math, link, image, softBreak, hardBreak };

        Kind kind = Kind::text;
        juce::String text;                // text, code, math: the characters; link, image: the destination
        juce::String title;               // link, image: the title, empty when none
        std::vector<MdInline> children;   // emphasis, strong, strike, link; image: the alt text

        bool operator== (const MdInline&) const = default;
    };

    struct MdBlock
    {
        enum class Kind { paragraph, heading, quote, bulletList, orderedList, item, code, math, rule, table };
        enum class Align { none, left, centre, right };

        Kind kind = Kind::paragraph;
        int level = 0;                    // heading: 1 to 6
        int start = 1;                    // orderedList: the first number
        bool tight = true;                // a list: no blank line between or inside its items
        int task = -1;                    // item: -1 not a task, 0 "[ ]", 1 "[x]"
        juce::String info, literal;       // code: the info string and the content; math: the TeX source
        std::vector<MdInline> inlines;    // paragraph, heading
        std::vector<MdBlock> children;    // quote, the lists (their items), item
        std::vector<Align> aligns;        // table: one per column
        std::vector<std::vector<std::vector<MdInline>>> rows;   // table: the header row, then the body; one entry per cell

        bool operator== (const MdBlock&) const = default;
    };

    struct MarkdownDocument
    {
        std::vector<MdBlock> blocks;

        bool operator== (const MarkdownDocument&) const = default;
    };

    MarkdownDocument parseMarkdown (const juce::String& source, MarkdownProfile);

    /** The text a reader sees: blocks on their own lines, breaks as line endings, no markup. For the
        accessible title and for tests. */
    juce::String markdownPlainText (const MarkdownDocument&);

    /** The tree, one node per line and indented by depth, for tests and diagnostics. */
    juce::String markdownTreeText (const MarkdownDocument&);
}
