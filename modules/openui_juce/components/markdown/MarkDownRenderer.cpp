// MarkDownRenderer (Milestone 5, Task 2.3, MOO-950). Included by Markdown.cpp, after MdLayout.cpp and (through the unity build)
// after TextBlocks.cpp, whose CodeBlock it reuses. Reference: docs/plans/research/m5-reference-behaviour.md section 14.
//
// The text is laid out and painted by MdLayout (CommonMark only, this component's profile). A fenced or indented block is not
// painted by the layout: the layout reserves its height and reports its rectangle, and this view puts one M4 CodeBlock on
// each rectangle, reused by index across re-parses (R10), so the block keeps its copy button and its highlighting.
// VARIANTS: clear (nothing painted, no padding), card (the field surface) and sunk (the ground), the last two with padding 16
// and the theme's `radiusLarge` (the reference's 8 px is a CSS value; the theme owns corners here, Ruling M6).
// LINKS: a click sends `OpenUrl(href)` through Runtime::trigger, the path a Button's OpenUrl action takes, so the host
// decides what opens (the reference's target="_blank"). The view never opens a URL itself.

namespace openui::render
{
    namespace
    {
        constexpr int mrBoxPad = 16;   // card and sunk padding, px

        class MarkDownRendererView final : public RenderedComponent, public markdown::MarkdownView, public InkProbe
        {
        public:
            MarkDownRendererView()  { layout.setPaintCodeBlocks (false); }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                runtime = ctx.runtime;
                formName = ctx.formName;
                const auto text = lang::toJsString (p.props["textMarkdown"]);
                const auto raw = lang::toJsString (p.props["variant"]);
                const auto nextVariant = raw == "card" || raw == "sunk" ? raw : juce::String();

                // Only a change in what the height depends on (the text, the variant's padding) asks the panel to re-measure: an
                // unchanged re-parse must not resize it (carried from the 2.3 review).
                bool sizeChanged = false;

                if (nextVariant != variant)
                {
                    variant = nextVariant;
                    sizeChanged = true;
                    requestRepaint();
                }

                if (! parsed || text != shown)
                {
                    shown = text;
                    parsed = true;
                    sizeChanged = true;
                    // ponytail: the whole text is re-parsed and re-laid out on every streamed chunk, so one paragraph of n characters costs O(n) per chunk
                    // and O(n squared) over the stream (about 16 ms a chunk at 1,500 characters, Ruling M12). Upgrade path: a prefix line-layout cache.
                    layout.setMarkdown (text, markdown::MdProfile::commonMark);
                    requestRepaint();
                }

                applyTokens();
                syncCodeBlocks();

                if (sizeChanged)
                {
                    invalidatePreferredSize();
                }
            }

            int getPreferredHeight (int width) override
            {
                applyTokens();
                return layout.heightFor (contentWidthFor (width)) + 2 * padding();
            }

            int getPreferredWidth (int maxWidth) override  { return maxWidth; }

            void resized() override  { syncCodeBlocks(); }

            void lookAndFeelChanged() override
            {
                applyTokens();
                requestRepaint();
            }

            void parentHierarchyChanged() override  { applyTokens(); }

            void requestRepaint()
            {
                ++repaints;
                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                const auto& t = applyTokens();
                const auto fill = fillColour();

                if (! fill.isTransparent())
                {
                    g.setColour (fill);
                    g.fillRoundedRectangle (getLocalBounds().toFloat(), t.radiusLarge);
                }

                layout.paint (g, contentArea());
            }

            //==================================================================
            void mouseMove (const juce::MouseEvent& e) override
            {
                setMouseCursor (placedLayout().linkAt (toLayout (e.position)).has_value() ? juce::MouseCursor::PointingHandCursor
                                                                                    : juce::MouseCursor::NormalCursor);
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                if (e.mouseWasDraggedSinceMouseDown())
                    return;

                if (const auto href = placedLayout().linkAt (toLayout (e.position)))
                    openLink (*href);
            }

            //==================================================================
            // MarkdownView
            int linkCount() override  { return (int) placedLayout().links().size(); }

            juce::Rectangle<float> linkBounds (int index) override
            {
                const auto& all = placedLayout().links();
                return index >= 0 && index < (int) all.size() ? all[(size_t) index].bounds.translated ((float) padding(), (float) padding())
                                                              : juce::Rectangle<float>();
            }

            int repaintRequests() const override  { return repaints; }
            int layoutsComputed() const override  { return layout.layoutsComputed(); }

            bool clickLink (int index) override
            {
                const auto& all = placedLayout().links();

                if (index < 0 || index >= (int) all.size())
                    return false;

                openLink (all[(size_t) index].href);
                return true;
            }

            std::vector<juce::Colour> textColours() override  { return placedLayout().textColours(); }
            int codeBlockCount() const override  { return (int) codeViews.size(); }

            juce::Component* codeBlock (int index) override
            {
                return index >= 0 && index < (int) codeViews.size() ? codeViews[(size_t) index].get() : nullptr;
            }

            int padding() const override  { return variant.isEmpty() ? 0 : mrBoxPad; }
            float cornerRadius() const override  { return variant.isEmpty() ? 0.0f : theme::themeOf (*this).radiusLarge; }

            juce::Colour fillColour() const override
            {
                if (variant.isEmpty())
                    return juce::Colours::transparentBlack;

                return fillFor (variant);
            }

            //==================================================================
            // InkProbe: the body text is painted here, over the variant's fill.
            std::optional<juce::Colour> paintedInk() const override
            {
                if (shown.isEmpty())
                    return std::nullopt;

                return getLookAndFeel().findColour (juce::Label::textColourId);
            }

            bool textInChildren() const override  { return false; }

        private:
            /** The layout, placed at the width this view is laid out at, so its links and code rectangles answer for it. */
            markdown::MdLayout& placedLayout()
            {
                applyTokens();
                layout.heightFor (contentWidthFor (getWidth()));
                return layout;
            }

            int contentWidthFor (int width) const  { return std::max (1, width - 2 * padding()); }

            juce::Rectangle<int> contentArea() const
            {
                const auto pad = padding();
                return { pad, pad, contentWidthFor (getWidth()), std::max (1, getHeight() - 2 * pad) };
            }

            juce::Point<float> toLayout (juce::Point<float> p) const  { return p - juce::Point<float> ((float) padding(), (float) padding()); }

            /** The fill of the "card" or "sunk" variant. Under the OpenUI look it is the theme's field or ground. Under a host
                look it comes from the host's own window background, so text in the host's text colour is readable on it: sunk
                is the background itself, card is the background nudged a few percent toward the text colour. */
            juce::Colour fillFor (const juce::String& which) const
            {
                if (markdown::mdUnderOpenUILook (*this))
                {
                    const auto& t = theme::themeOf (*this);
                    return which == "sunk" ? t.ground : t.field;
                }

                const auto& look = getLookAndFeel();
                const auto background = look.findColour (juce::ResizableWindow::backgroundColourId);
                return which == "sunk" ? background
                                       : background.interpolatedWith (look.findColour (juce::Label::textColourId), 0.08f);
            }

            /** Tokens, body ink and secondary ink as the look resolves them now; the layout empties its cache when any changed.
                Called from paint() and from every look hook, never cached across one (the theme contract). The rule for a host look
                (Ruling M6) is markdown::mdApplyTokens, shared with the text components' views. */
            const theme::Tokens& applyTokens()
            {
                return markdown::mdApplyTokens (layout, hostTokens, *this, getLookAndFeel().findColour (juce::Label::textColourId),
                                                variant.isEmpty() ? std::nullopt : std::optional<juce::Colour> (fillFor (variant)));
            }

            void syncCodeBlocks()
            {
                if (getWidth() <= 0)
                    return;

                const auto blocks = placedLayout().codeBlocks();   // a copy: the layout may re-place
                const auto pad = (float) padding();

                while (codeViews.size() > blocks.size())
                    codeViews.pop_back();   // a child is removed from its parent by its own destructor

                while (codeViews.size() < blocks.size())
                {
                    codeViews.push_back (std::make_unique<TbCodeBlock>());
                    addAndMakeVisible (*codeViews.back());
                }

                codeShown.resize (codeViews.size());   // once, now the child count is final

                for (size_t i = 0; i < blocks.size(); ++i)
                {
                    if (codeShown[i].language != blocks[i].language || codeShown[i].source != blocks[i].source)
                    {
                        codeShown[i].language = blocks[i].language;
                        codeShown[i].source = blocks[i].source;
                        auto* props = new juce::DynamicObject();
                        props->setProperty ("language", blocks[i].language == "text" ? juce::String() : blocks[i].language);
                        props->setProperty ("codeString", blocks[i].source);
                        codeViews[i]->update ({ juce::var (props), {} }, RenderContext{});
                    }

                    codeViews[i]->setBounds (blocks[i].bounds.translated (pad, pad).toNearestInt());
                }
            }

            void openLink (const juce::String& href)  { markdown::mdOpenLink (runtime, formName, href); }

            struct CodeSource { juce::String language, source; };

            int repaints = 0;
            markdown::MdHostTokens hostTokens;
            markdown::MdLayout layout;
            juce::String variant, shown;
            bool parsed = false;
            lang::Runtime* runtime = nullptr;
            juce::String formName;
            std::vector<std::unique_ptr<TbCodeBlock>> codeViews;
            std::vector<CodeSource> codeShown;
        };
    }

    namespace
    {
        void registerMarkDownRenderer (ComponentRegistry& registry)
        {
            registry.add (standardComponent ("MarkDownRenderer", {}, [] { return std::make_unique<MarkDownRendererView>(); }));
        }
    }
}
