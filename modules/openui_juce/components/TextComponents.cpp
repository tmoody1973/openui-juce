#include "Standard.h"
#include "MarkdownView.h"

#include <algorithm>
#include <cmath>
#include <set>

// TextContent, Label, InlineHeader, CardHeader (design 6.10): juce::Labels sized from the reference type scale.
//
// TYPE SCALE, from the pinned reference package @openuidev/react-ui 0.20.3,
// tools/export-library/node_modules/@openuidev/react-ui/dist/openui-defaults.css (`--openui-text-*`, all px;
// the shorthand is `weight size/line-height family`):
//
//      CSS variable                    weight  size   line-height   used by
//      --openui-text-body-sm            400    14 px   1.5          TextContent size "small"
//      --openui-text-body-default       400    16 px   1.5          TextContent "default"; Label; InlineHeader
//                                                                   description; CardHeader subtitle
//      --openui-text-body-lg            400    18 px   1.5          TextContent "large"
//      --openui-text-body-sm-heavy      560    14 px   1.5          TextContent "small-heavy"
//      --openui-text-body-default-heavy 560    16 px   1.5          InlineHeader heading
//      --openui-text-body-lg-heavy      560    18 px   1.5          TextContent "large-heavy"
//      --openui-text-heading-sm         600    18 px   1.25         CardHeader title
//      letter-spacing on all of them: -0.01em (heading-sm too); family "Inter", sans-serif.
//
// Which component uses which, from dist/styles/*.css: label.css (.openui-label: body-default),
// inlineHeader.css (heading body-default-heavy, description body-default, column gap --openui-space-3xs = 2 px),
// cardHeader.css (.openui-header: column, gap --openui-space-xs = 6 px, margin-bottom --openui-space-2xs = 4 px;
// title heading-sm; subtitle body-default), and genui-lib/TextContent/index.tsx (the size -> variable map).
// Space tokens: 3xs 2 px, 2xs 4 px, xs 6 px (dist/openui-defaults.css `--openui-space-*`).
//
// What JUCE cannot express, and what is done instead:
//   * Weights 560 and 600 (variable-font axes): a heavy style is JUCE's "Bold".
//   * Family "Inter": the default sans-serif; Inter is not bundled.
//   * line-height: juce::Label draws lines one font height apart. One line is centred in a box of
//     round(size * line-height) px (24, 27, 21, 23 px), like a CSS line box; extra lines are one font
//     height apart, not one line-height apart.
//   * letter-spacing -0.01em: Font::withExtraKerningFactor (-0.01), a fraction of JUCE's font height.
//   * Markdown (MOO-950): TextContent text is full Markdown (TextContentWrapper: GFM, $$ math, line breaks),
//     InlineHeader heading and description inline Markdown (InlineMarkdownRenderer), each drawn by a
//     MarkdownView. Each line sits in a full line box there (lines are line-height apart, not font height).
//     A link click runs @OpenUrl through the Runtime (an `open_url` host event, as a Button's). Label and
//     CardHeader are plain text in the reference (components/CardHeader/CardHeader.js), and stay juce::Labels.
//     Colours: the default LookAndFeel's text colour; the reference's secondary text colour (subtitle,
//     description) is a theme colour, Milestone 5.

namespace openui::render
{
    namespace
    {
        struct TextStyle
        {
            float sizePixels;
            bool heavy;
            float lineHeight;   // a multiple of the size
        };

        constexpr TextStyle textBodySm           { 14.0f, false, 1.5f };
        constexpr TextStyle textBodyDefault      { 16.0f, false, 1.5f };
        constexpr TextStyle textBodyLg           { 18.0f, false, 1.5f };
        constexpr TextStyle textBodySmHeavy      { 14.0f, true, 1.5f };
        constexpr TextStyle textBodyDefaultHeavy { 16.0f, true, 1.5f };
        constexpr TextStyle textBodyLgHeavy      { 18.0f, true, 1.5f };
        constexpr TextStyle textHeadingSm        { 18.0f, true, 1.25f };
        constexpr TextStyle textHeadingXs        { 16.0f, true, 1.25f };   // markdown h1-h6 (textContentWrapper.css)

        constexpr float textLetterSpacingEm = -0.01f;
        constexpr int textSpaceXs = 6, textSpace2xs = 4, textSpace3xs = 2;

        TextStyle textBodyStyle (const juce::String& size)
        {
            if (size == "small")       return textBodySm;
            if (size == "large")       return textBodyLg;
            if (size == "small-heavy") return textBodySmHeavy;
            if (size == "large-heavy") return textBodyLgHeavy;

            return textBodyDefault;   // "default", unset, or unknown: the reference's fallback
        }

        juce::Font textFontFor (const TextStyle& style)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultSansSerifFontName())
                                   .withStyle (style.heavy ? "Bold" : "Regular")
                                   .withPointHeight (style.sizePixels))
                .withExtraKerningFactor (textLetterSpacingEm);
        }

        int textLineBox (const TextStyle& style)
        {
            // Half up: 18 px at 1.25 is a 22.5 px line box, 23 here (juce::roundToInt rounds half to even).
            return (int) std::floor (style.sizePixels * style.lineHeight + 0.5f);
        }

        /** One styled juce::Label inside a text block, and what is known about its size. */
        struct TextRun
        {
            explicit TextRun (const TextStyle& s)  : style (s), font (textFontFor (s))
            {
                label.setFont (font);
                label.setJustificationType (juce::Justification::topLeft);
                label.setMinimumHorizontalScale (1.0f);
                label.setInterceptsMouseClicks (false, false);
                label.setEditable (false);
                label.setBorderSize ({ 0, 0, 0, 0 });
            }

            /** Lines `text` takes at `width`, wrapped exactly as Label's drawFittedText wraps. */
            int lineCount (int width)
            {
                if (text.isEmpty())
                    return 0;

                if (width != measuredWidth)
                {
                    juce::GlyphArrangement glyphs;
                    glyphs.addFittedText (font, text, 0.0f, 0.0f, (float) std::max (1, width), 1.0e6f,
                                          juce::Justification::topLeft, 1000000, 1.0f);
                    std::set<int> baselines;

                    for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
                        baselines.insert (juce::roundToInt (glyphs.getGlyph (i).getBaselineY() * 16.0f));

                    measuredLines = std::max (1, (int) baselines.size());
                    measuredWidth = width;
                }

                return measuredLines;
            }

            int fontHeight() const  { return (int) std::ceil (font.getHeight()); }

            /** Space above and below the text that centres one line in its line box. */
            int padding() const  { return std::max (0, textLineBox (style) - fontHeight()); }

            int heightAt (int width)
            {
                const auto lines = lineCount (width);

                if (lines == 0)
                    return 0;

                return padding() + (int) std::ceil ((float) lines * font.getHeight());
            }

            int naturalWidth() const
            {
                float widest = 0.0f;

                for (const auto& line : juce::StringArray::fromLines (text))
                    widest = std::max (widest, juce::GlyphArrangement::getStringWidth (font, line));

                return (int) std::ceil (widest) + 1;
            }

            void setText (const juce::String& newText)
            {
                if (newText == text)
                    return;

                text = newText;
                measuredWidth = -1;
                label.setText (text, juce::dontSendNotification);
            }

            void setStyle (const TextStyle& s)
            {
                font = textFontFor (s);
                style = s;
                measuredWidth = -1;
                label.setFont (font);
            }

            bool hasStyle (const TextStyle& s) const
            {
                return juce::exactlyEqual (s.sizePixels, style.sizePixels) && s.heavy == style.heavy
                       && juce::exactlyEqual (s.lineHeight, style.lineHeight);
            }

            juce::Label label;
            TextStyle style;
            juce::Font font;
            juce::String text;
            bool present = true;   // does the element exist at all (a CSS box, even an empty one)
            int measuredWidth = -1, measuredLines = 0;
        };

        /** A column of one to two runs with a gap between them and a margin below: all four text components. */
        class TextBlock : public RenderedComponent
        {
        public:
            TextBlock (std::initializer_list<TextStyle> styles, int gapBetween, int marginBelow)
                : gap (gapBetween), bottomMargin (marginBelow)
            {
                for (const auto& s : styles)
                {
                    runs.push_back (std::make_unique<TextRun> (s));
                    addAndMakeVisible (runs.back()->label);
                }
            }

            void resized() override
            {
                int y = 0;
                bool first = true;

                for (auto& run : runs)
                {
                    run->label.setVisible (run->present);

                    if (! run->present)
                        continue;

                    y += first ? 0 : gap;
                    first = false;
                    const auto height = run->heightAt (getWidth());
                    const auto pad = run->padding();
                    run->label.setBorderSize ({ pad / 2, 0, pad - pad / 2, 0 });
                    run->label.setBounds (0, y, getWidth(), height);
                    y += height;
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0, shown = 0;

                for (auto& run : runs)
                    if (run->present)
                    {
                        total += (shown++ > 0 ? gap : 0) + run->heightAt (std::max (1, width));
                    }

                return shown == 0 ? 0 : total + bottomMargin;
            }

            int getPreferredWidth (int maxWidth) override
            {
                int widest = 0;

                for (auto& run : runs)
                    if (run->present)
                        widest = std::max (widest, run->naturalWidth());

                return std::min (widest, std::max (0, maxWidth));
            }

        protected:
            /** After the runs' text or style changed: lay out again and tell the enclosing Stacks. */
            void changed()
            {
                resized();
                invalidatePreferredSize();
            }

            std::vector<std::unique_ptr<TextRun>> runs;

        private:
            int gap, bottomMargin;
        };

        juce::String textProp (const ComponentProps& p, const char* name)
        {
            return lang::toJsString (p.props[name]);   // number-safe: 5 shows "5", NaN shows "NaN"
        }

        MarkdownView::Typography textMarkdownTypography (const TextStyle& body)
        {
            return { textFontFor (body), textLineBox (body), textFontFor (textHeadingXs), textLineBox (textHeadingXs) };
        }

        /** TextContent and InlineHeader: a column of Markdown views, each shown only while `present`. */
        class MarkdownTextBlock : public RenderedComponent
        {
        public:
            MarkdownTextBlock (std::initializer_list<TextStyle> styles, int gapBetween, lang::MarkdownProfile p)
                : gap (gapBetween), profile (p)
            {
                for (const auto& style : styles)
                {
                    auto& part = parts.emplace_back();
                    part.view = std::make_unique<MarkdownView>();
                    part.view->setTypography (textMarkdownTypography (style));
                    part.view->onLinkClicked = [this] (const juce::String& url, const juce::String& text) { openLink (url, text); };
                    addAndMakeVisible (*part.view);
                }
            }

            void resized() override
            {
                int y = 0;
                bool first = true;

                for (auto& part : parts)
                {
                    part.view->setVisible (part.present);

                    if (! part.present)
                        continue;

                    y += first ? 0 : gap;
                    first = false;
                    const auto height = part.view->heightForWidth (getWidth());
                    part.view->setBounds (0, y, getWidth(), height);
                    y += height;
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0, shown = 0;

                for (auto& part : parts)
                    if (part.present)
                        total += (shown++ > 0 ? gap : 0) + part.view->heightForWidth (std::max (1, width));

                return total;
            }

            int getPreferredWidth (int maxWidth) override
            {
                int widest = 0;

                for (auto& part : parts)
                    if (part.present)
                        widest = std::max (widest, part.view->naturalWidth());

                return std::min (widest, std::max (0, maxWidth));
            }

        protected:
            /** Part `index` shows `text`; with `style`, in that body style. Lays out again when anything changed. */
            void show (size_t index, const juce::String& text, bool present, const TextStyle* style = nullptr)
            {
                auto& part = parts[index];
                bool changed = std::exchange (part.present, present) != present;

                if (style != nullptr)
                    changed = part.view->setTypography (textMarkdownTypography (*style)) || changed;

                changed = part.view->setMarkdown (text, profile) || changed;

                if (changed)
                {
                    resized();
                    invalidatePreferredSize();
                }
            }

            void keepContext (const RenderContext& ctx)
            {
                runtime = ctx.runtime;
                formName = ctx.formName;
            }

        private:
            /** A link runs @OpenUrl, as a Button whose action is `@OpenUrl(url)` would (Runtime::trigger). */
            void openLink (const juce::String& url, const juce::String& text)
            {
                if (runtime == nullptr)
                    return;

                auto* action = new lang::ActionValue();
                action->steps.push_back ({ "OpenUrl", { url }, {}, nullptr, false });
                runtime->trigger (text, formName, juce::var (action));   // may delete this component: touch nothing after
            }

            struct Part
            {
                std::unique_ptr<MarkdownView> view;
                bool present = true;
            };

            std::vector<Part> parts;
            const int gap;
            const lang::MarkdownProfile profile;
            lang::Runtime* runtime = nullptr;
            juce::String formName;
        };

        //==========================================================================
        class TextContentComponent final : public MarkdownTextBlock
        {
        public:
            TextContentComponent()  : MarkdownTextBlock ({ textBodyDefault }, 0, lang::MarkdownProfile::fullText) {}

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                keepContext (ctx);
                const auto style = textBodyStyle (textProp (p, "size"));
                show (0, textProp (p, "text"), true, &style);
            }
        };

        class LabelComponent final : public TextBlock
        {
        public:
            LabelComponent()  : TextBlock ({ textBodyDefault }, 0, 0) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setText (textProp (p, "text"));
                changed();
            }
        };

        /** `if (!heading && !description) return null`; each part exists only when it has text. */
        class InlineHeaderComponent final : public MarkdownTextBlock
        {
        public:
            InlineHeaderComponent()
                : MarkdownTextBlock ({ textBodyDefaultHeavy, textBodyDefault }, textSpace3xs, lang::MarkdownProfile::inlineText) {}

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                keepContext (ctx);
                const auto heading = textProp (p, "heading"), description = textProp (p, "description");
                show (0, heading, heading.isNotEmpty());
                show (1, description, description.isNotEmpty());
            }
        };

        /** The title row always exists (it is empty without a title); the subtitle only when given. */
        class CardHeaderComponent final : public TextBlock
        {
        public:
            CardHeaderComponent()  : TextBlock ({ textHeadingSm, textBodyDefault }, textSpaceXs, textSpace2xs) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "subtitle"));
                runs[1]->present = runs[1]->text.isNotEmpty();
                changed();
            }
        };
    }

    void registerTextComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("TextContent", {}, [] { return std::make_unique<TextContentComponent>(); }));
        registry.add (standardComponent ("Label", {}, [] { return std::make_unique<LabelComponent>(); }));
        registry.add (standardComponent ("InlineHeader", {}, [] { return std::make_unique<InlineHeaderComponent>(); }));
        registry.add (standardComponent ("CardHeader", {}, [] { return std::make_unique<CardHeaderComponent>(); }));
    }
}
