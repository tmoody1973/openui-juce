#include "Standard.h"
#include "ToneLabel.h"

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
//   * Markdown (TextContent, InlineHeader and CardHeader text are markdown in the reference): shown as
//     plain text until Milestone 5. Colours: the default LookAndFeel's text colour; the reference's
//     secondary text colour (subtitle, description) is a theme colour, also Milestone 5.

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

            /** The widest line unwrapped; kept until the text or the style changes, as lineCount is (shaping is slow). */
            int naturalWidth() const
            {
                if (natural < 0)
                {
                    float widest = 0.0f;

                    for (const auto& line : juce::StringArray::fromLines (text))
                        widest = std::max (widest, juce::GlyphArrangement::getStringWidth (font, line));

                    natural = (int) std::ceil (widest) + 1;
                }

                return natural;
            }

            void setText (const juce::String& newText)
            {
                if (newText == text)
                    return;

                text = newText;
                measuredWidth = natural = -1;
                label.setText (text, juce::dontSendNotification);
            }

            void setStyle (const TextStyle& s)
            {
                font = textFontFor (s);
                style = s;
                measuredWidth = natural = -1;
                label.setFont (font);
            }

            bool hasStyle (const TextStyle& s) const
            {
                return juce::exactlyEqual (s.sizePixels, style.sizePixels) && s.heavy == style.heavy
                       && juce::exactlyEqual (s.lineHeight, style.lineHeight);
            }

            ToneLabel label;
            TextStyle style;
            juce::Font font;
            juce::String text;
            bool present = true;   // does the element exist at all (a CSS box, even an empty one)
            int measuredWidth = -1, measuredLines = 0;
            mutable int natural = -1;   // naturalWidth(), -1 until measured
        };

        /** A column of one to two runs with a gap between them and a margin below: all four text components. */
        class TextBlock : public RenderedComponent, public InkProbe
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
                int y = contentTop;
                bool first = true;
                const auto width = contentWidth (getWidth());

                for (auto& run : runs)
                {
                    run->label.setVisible (run->present);

                    if (! run->present)
                        continue;

                    y += first ? 0 : gap;
                    first = false;
                    const auto height = run->heightAt (width);
                    const auto pad = run->padding();
                    run->label.setBorderSize ({ pad / 2, 0, pad - pad / 2, 0 });
                    run->label.setBounds (contentLeft, y, width, height);
                    y += height;
                }
            }

            int getPreferredHeight (int width) override
            {
                int total = 0, shown = 0;

                for (auto& run : runs)
                    if (run->present)
                    {
                        total += (shown++ > 0 ? gap : 0) + run->heightAt (contentWidth (width));
                    }

                return shown == 0 ? 0 : total + bottomMargin + contentTop;
            }

            /** The colour the first shown run's text is painted in now (a Label reads its colour at paint time). */
            std::optional<juce::Colour> paintedInk() const override
            {
                for (const auto& run : runs)
                    if (run->present)
                        return run->label.findColour (juce::Label::textColourId);

                return std::nullopt;
            }

            bool textInChildren() const override  { return true; }

            bool isSecondary() const override
            {
                for (const auto& run : runs)
                    if (run->present)
                        return run->label.isSecondary();

                return false;
            }

            int getPreferredWidth (int maxWidth) override
            {
                int widest = 0;

                for (auto& run : runs)
                    if (run->present)
                        widest = std::max (widest, run->naturalWidth());

                return std::min (widest + contentLeft + contentRight, std::max (0, maxWidth));
            }

        protected:
            /** Room kept free around the runs (the card family's border and padding); 0 for the plain text blocks. */
            int contentLeft = 0, contentRight = 0, contentTop = 0;

            int contentWidth (int width) const  { return std::max (1, width - contentLeft - contentRight); }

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

        //==========================================================================
        class TextContentComponent final : public TextBlock
        {
        public:
            TextContentComponent()  : TextBlock ({ textBodyDefault }, 0, 0) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setStyle (textBodyStyle (textProp (p, "size")));
                runs[0]->setText (textProp (p, "text"));
                changed();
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
        class InlineHeaderComponent final : public TextBlock
        {
        public:
            InlineHeaderComponent()  : TextBlock ({ textBodyDefaultHeavy, textBodyDefault }, textSpace3xs, 0) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setText (textProp (p, "heading"));
                runs[1]->setText (textProp (p, "description"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                changed();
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
