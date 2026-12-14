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
                const auto nextVariant = lang::toJsString (p.props["variant"]);

                if (nextVariant != variant)
                {
                    variant = nextVariant == "card" || nextVariant == "sunk" ? nextVariant : juce::String();
                    repaint();
                }

                if (! parsed || text != shown)
                {
                    shown = text;
                    parsed = true;
                    layout.setMarkdown (text, markdown::MdProfile::commonMark);
                    repaint();
                }

                applyTokens();
                syncCodeBlocks();
                invalidatePreferredSize();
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
                repaint();
            }

            void parentHierarchyChanged() override  { applyTokens(); }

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
                setMouseCursor (layout.linkAt (toLayout (e.position)).has_value() ? juce::MouseCursor::PointingHandCursor
                                                                                    : juce::MouseCursor::NormalCursor);
            }

            void mouseUp (const juce::MouseEvent& e) override
            {
                if (e.mouseWasDraggedSinceMouseDown())
                    return;

                if (const auto href = layout.linkAt (toLayout (e.position)))
                    openLink (*href);
            }

            //==================================================================
            // MarkdownView
            int linkCount() const override  { return (int) placedLayout().links().size(); }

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

                const auto& t = theme::themeOf (*this);
                return variant == "sunk" ? t.ground : t.field;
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
            markdown::MdLayout& placedLayout() const
            {
                auto& self = const_cast<MarkDownRendererView&> (*this);
                self.applyTokens();
                self.layout.heightFor (contentWidthFor (getWidth()));
                return self.layout;
            }

            int contentWidthFor (int width) const  { return std::max (1, width - 2 * padding()); }

            juce::Rectangle<int> contentArea() const
            {
                const auto pad = padding();
                return { pad, pad, contentWidthFor (getWidth()), std::max (1, getHeight() - 2 * pad) };
            }

            juce::Point<float> toLayout (juce::Point<float> p) const  { return p - juce::Point<float> ((float) padding(), (float) padding()); }

            /** Tokens, body ink and secondary ink as the look resolves them now; the layout empties its cache when any changed.
                Called from paint() and from every look hook, never cached across one (the theme contract). */
            const theme::Tokens& applyTokens()
            {
                const auto& t = theme::themeOf (*this);
                layout.setTokens (t, getLookAndFeel().findColour (juce::Label::textColourId), theme::secondaryInkOf (*this));
                return t;
            }

            void syncCodeBlocks()
            {
                if (getWidth() <= 0)
                    return;

                const auto blocks = placedLayout().codeBlocks();   // a copy: the layout may re-place
                const auto pad = (float) padding();

                while (codeViews.size() > blocks.size())
                    codeViews.pop_back();   // a child is removed from its parent by its own destructor

                for (size_t i = 0; i < blocks.size(); ++i)
                {
                    if (i >= codeViews.size())
                    {
                        codeViews.push_back (std::make_unique<TbCodeBlock>());
                        addAndMakeVisible (*codeViews.back());
                        codeShown.resize (codeViews.size());
                    }

                    if (codeShown.size() < codeViews.size())
                        codeShown.resize (codeViews.size());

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

                codeShown.resize (codeViews.size());
            }

            void openLink (const juce::String& href)
            {
                if (runtime == nullptr)
                    return;

                // trigger() may delete the Panel and this view: copies on the stack, no member read after it.
                auto* rt = runtime;
                const auto form = formName;
                auto* action = new lang::ActionValue();
                lang::ActionStep step;
                step.action = "OpenUrl";
                step.args.add (href);
                action->steps.push_back (std::move (step));
                rt->trigger (href, form, juce::var (action));
            }

            struct CodeSource { juce::String language, source; };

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
