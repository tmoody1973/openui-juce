#pragma once

#include "MdParse.h"
#include "../../theme/Theme.h"

#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

// Markdown layout for MarkDownRenderer, TextContent and InlineMarkdownRenderer (Milestone 5, Track 2, MOO-950).
// Each block becomes AttributedStrings laid out with TextLayout (juce_TextLayout.h createLayout, draw, getHeight), plus a few
// hand-drawn shapes (code background, quote bar, rule, checkbox, strike line). The result of one top-level block at one width
// is cached, so a re-parse on every streamed chunk only lays out the blocks whose text changed. Spacing: research 14.

namespace openui::render::markdown
{
    /** A clickable run of a link, in the coordinates of the area the layout was last placed in. A wrapped link has one per line. */
    struct MdLink
    {
        juce::Rectangle<float> bounds;
        juce::String href;
    };

    /** A fenced or indented code block as placed: where it is, its language ("text" when none) and its trimmed source. A view that
        draws its own CodeBlock child puts it on `bounds` and calls setPaintCodeBlocks (false); the layout still reserves the height. */
    struct MdCodeBlock
    {
        juce::Rectangle<float> bounds;
        juce::String language, source;
    };

    namespace layoutimpl { struct BlockLayout; }

    /** Implemented by MarkDownRenderer so a test, or the stillness check, can read and drive it without a mouse. `clickLink` runs
        exactly what a click on that link runs (an OpenUrl action sent to the host) and is false for an index with no link.
        `codeBlock` is the live CodeBlock child of the n-th fenced or indented block, or null. */
    struct MarkdownView
    {
        virtual ~MarkdownView() = default;
        virtual int linkCount() = 0;
        virtual juce::Rectangle<float> linkBounds (int index) = 0;   // in the view's own coordinates (padding included), empty for no link
        virtual bool clickLink (int index) = 0;
        virtual std::vector<juce::Colour> textColours() = 0;
        virtual int codeBlockCount() const = 0;
        virtual juce::Component* codeBlock (int index) = 0;
        virtual int padding() const = 0;             // 0 for "clear", 16 for "card" and "sunk"
        virtual float cornerRadius() const = 0;      // the theme's radiusLarge for "card" and "sunk", else 0
        virtual juce::Colour fillColour() const = 0; // transparent for "clear"
        virtual int repaintRequests() const = 0;     // repaints the view asked for itself, so a test can tell an idle update from a busy one
        virtual int layoutsComputed() const = 0;     // text layouts built so far
    };

    /** Message thread only. A view holds one, calls setMarkdown on each re-parse, heightFor to size itself, paint from paint(),
        and dropThemeCache from lookAndFeelChanged (colours and fonts are baked into the layouts). */
    class MdLayout
    {
    public:
        MdLayout();
        ~MdLayout();

        /** Parses with `profile` and calls setContent. */
        void setMarkdown (const juce::String&, MdProfile);

        /** Replaces the document. Cache entries of blocks that are no longer in it are dropped; the rest are kept. */
        void setContent (std::vector<MdBlock>);

        /** The colours the layouts bake in. A different token set than last time empties the cache; the same one costs nothing.
            Call it with `theme::themeOf (*this)` from paint(): never keep the tokens across a look change. */
        void setTokens (const theme::Tokens&);

        /** As above, with the body ink and the secondary ink (list markers, checkbox outlines) the view resolved in paint(): the ink
            from the host look's text colour, the secondary ink from `theme::secondaryInkOf (*this)`. Any of the three changing empties
            the cache, so a host look that recolours its text is followed. */
        void setTokens (const theme::Tokens&, juce::Colour ink, juce::Colour secondaryInk);

        /** False when the view overlays its own CodeBlock on each codeBlocks() rect: the built-in code painting is skipped. */
        void setPaintCodeBlocks (bool shouldPaint) noexcept { paintCode = shouldPaint; }
        const std::vector<MdCodeBlock>& codeBlocks() const noexcept { return allCode; }

        /** Height in pixels at `width` (at least 1 is used). Places the layout, so links() and linkAt() answer for this width. */
        int heightFor (int width);

        /** Draws into `area`, placing at area.getWidth(). linkAt and links use the top-left of `area` as their origin. */
        void paint (juce::Graphics&, juce::Rectangle<int> area);

        /** The destination of the link at `p` (relative to the top-left of the painted area), if any. */
        std::optional<juce::String> linkAt (juce::Point<float> p) const;

        const std::vector<MdLink>& links() const noexcept { return allLinks; }

        /** Empties the cache; the next heightFor or paint lays everything out again. */
        void dropThemeCache();

        /** The colour of every text run in the cached layouts as placed (links, body, code), for a test that checks a theme switch
            reached the laid-out text itself and not only the next paint. Empty before the first heightFor or paint. */
        std::vector<juce::Colour> textColours() const;

        /** Block layouts computed so far (cache misses), and cache entries held. For tests. */
        int layoutsComputed() const noexcept   { return computed; }
        int cachedEntries() const noexcept     { return (int) cache.size(); }

    private:
        struct Placed
        {
            std::shared_ptr<const layoutimpl::BlockLayout> layout;
            int top = 0;
        };

        void place (int width);

        std::vector<MdBlock> blocks;
        std::vector<juce::String> keys;
        const theme::Tokens* tokens;
        juce::Colour ink, secondaryInk;
        std::vector<MdCodeBlock> allCode;
        bool paintCode = true;
        int curWidth = -1, prevWidth = -1;
        std::map<std::pair<juce::String, int>, std::shared_ptr<const layoutimpl::BlockLayout>> cache;
        std::vector<Placed> placed;
        std::vector<MdLink> allLinks;
        int placedWidth = -1, totalHeight = 0, computed = 0;
    };
}
