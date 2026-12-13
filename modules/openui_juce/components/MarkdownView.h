#pragma once

#include "../lang/Markdown.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <map>
#include <vector>

namespace openui::render
{
    /** Draws a parsed Markdown document (lang/Markdown.h) with juce::AttributedString and juce::TextLayout
        (MOO-950). The text components own one each; it is a plain juce::Component, not a statement.

        Each line of text sits in a CSS line box: `bodyLine` or `headingLine` px high, the glyphs centred in it,
        so one line of body text is exactly as high as the reference's. Block spacing follows the reference
        stylesheet dist/styles/textContentWrapper.css (`.openui-text-content-markdown`): p + p 18, p before a
        list 8, heading 18 (8 before a p), li 8, ul 24, ol 20, a list inside an item 8 above, code 8, hr 48,
        blockquote 25 with a 4 px bar and 16 px inside it, a table 20; the first block has no space above and
        the last none below. Lists indent 20 px.

        Until the theme (Milestone 5) and CodeBlock (Milestone 4) land: text is the LookAndFeel's Label text
        colour, links its HyperlinkButton colour, code a TextEditor-background box; a code block is
        monospaced text in such a box, and `$$` math is its TeX source in the monospaced font. */
    class MarkdownView final : public juce::Component
    {
    public:
        struct Typography
        {
            juce::Font body { juce::FontOptions{} };
            int bodyLine = 24;                         // px per line of body text
            juce::Font heading { juce::FontOptions{} };
            int headingLine = 20;
        };

        MarkdownView();
        ~MarkdownView() override;

        /** Parses again only when the text or the profile changed; true when the document changed. */
        bool setMarkdown (const juce::String& source, lang::MarkdownProfile);

        /** True when the typography changed. */
        bool setTypography (const Typography&);

        /** Multiplies the alpha of every colour drawn (a secondary line, a disabled control). */
        void setInkAlpha (float);

        const lang::MarkdownDocument& document() const noexcept  { return doc; }
        const Typography& typography() const noexcept            { return type; }
        juce::String plainText() const                           { return lang::markdownPlainText (doc); }
        bool isEmpty() const noexcept                            { return doc.blocks.empty(); }

        int heightForWidth (int width);
        int naturalWidth();

        /** A click on a link: its destination and its text. Unset, links are drawn but a click passes through. */
        std::function<void (const juce::String& url, const juce::String& text)> onLinkClicked;

        struct LinkArea
        {
            juce::String url, text;
            juce::Rectangle<float> area;
        };

        /** Where each link is drawn at the current width (one entry per line a link is on). */
        std::vector<LinkArea> linkAreas();

        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void lookAndFeelChanged() override  { repaint(); }

        struct Laid;

    private:
        Laid& laidAt (int width);
        int linkAt (juce::Point<float>);
        void invalidate();

        lang::MarkdownDocument doc;
        juce::String source;
        lang::MarkdownProfile profile = lang::MarkdownProfile::fullText;
        bool parsed = false;
        Typography type;
        float inkAlpha = 1.0f;
        int hoveredLink = -1;
        std::map<int, std::unique_ptr<Laid>> cache;   // by width; cleared when the document or the type changes
    };
}
