#pragma once

#include "Standard.h"
#include "ToneLabel.h"
#include "markdown/MdView.h"

#include <algorithm>
#include <cmath>
#include <set>

// Names the component files share (Milestone 5, task 0.4). Moved here from the file that first needed them, unchanged: the text
// type scale, TextRun and TextBlock and textProp (TextComponents.cpp); buttonOutlineWash (Buttons.cpp); TblPagerButton
// (Table.cpp); MoCloseButton (Modal.cpp) with its moCross; dcPlace (Disclosure.cpp). They stay in an unnamed namespace, as they
// were: the module is one translation unit (openui_juce.cpp), so every file that includes this sees the one copy.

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

        /** One styled juce::Label inside a text block, and what is known about its size. A run is plain text unless useMarkdown is
            called (Task 2.4: Text, BoldText, InlineHeader, EntityList, IconText and ImageText inline; TextContent, a Callout's
            description and a step's details full). A markdown run keeps its label, which is then a transparent holder for the
            view: the bounds, the border, the visibility and the tone the components already set on the label all still apply, and
            the view reads its ink from the label. CardHeader, Card, ListBlock, ListItem and a context card's title stay plain. */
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

            /** Switches this run to markdown (once, before its first text), parsed under `profile`. */
            void useMarkdown (markdown::MdProfile profile)
            {
                if (md != nullptr)
                    return;

                md = std::make_unique<markdown::MdTextView> (profile);
                md->setBase (style.sizePixels, style.heavy, style.lineHeight);
                label.addAndMakeVisible (*md);
                label.setOverlay (md.get());
                label.setInterceptsMouseClicks (false, true);   // the view takes a click only on a link
            }

            /** Where a link click in this run goes. A plain run has none. */
            void setLinkTarget (const RenderContext& ctx)
            {
                if (md != nullptr)
                    md->setLinkTarget (ctx.runtime, ctx.formName);
            }

            bool isMarkdown() const noexcept  { return md != nullptr; }

            /** Lines `text` takes at `width`, wrapped exactly as Label's drawFittedText wraps (a plain run; a markdown run is sized by its view). */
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

            /** Space above and below the text that centres one line in its line box. A markdown run has its line boxes inside. */
            int padding() const  { return isMarkdown() ? 0 : std::max (0, textLineBox (style) - fontHeight()); }

            int heightAt (int width)
            {
                if (isMarkdown())
                    return text.isEmpty() ? 0 : md->heightFor (width);

                const auto lines = lineCount (width);

                if (lines == 0)
                    return 0;

                return padding() + (int) std::ceil ((float) lines * font.getHeight());
            }

            /** The widest line unwrapped; kept until the text or the style changes, as lineCount is (shaping is slow). */
            int naturalWidth() const
            {
                if (isMarkdown())   // the widest line when nothing wraps (a table or a code block counts as its text)
                    return text.isEmpty() ? 0 : md->naturalWidth() + 1;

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
                dirty = true;
                measuredWidth = natural = -1;
                label.setText (text, juce::dontSendNotification);   // the source: the layout and the tests read it

                // What a screen reader gets is the plain text, not the markup (ToneLabel hands it to JUCE's accessibility handler,
                // so no title is set here: R11 rule 3).
                if (md != nullptr)
                {
                    md->setMarkdown (text);
                    label.setAccessibleText (md->plainText());
                }
            }

            void setStyle (const TextStyle& s)
            {
                if (hasStyle (s))
                    return;

                font = textFontFor (s);
                style = s;
                dirty = true;
                measuredWidth = natural = -1;
                label.setFont (font);

                if (md != nullptr)
                    md->setBase (s.sizePixels, s.heavy, s.lineHeight);
            }

            bool hasStyle (const TextStyle& s) const
            {
                return juce::exactlyEqual (s.sizePixels, style.sizePixels) && s.heavy == style.heavy
                       && juce::exactlyEqual (s.lineHeight, style.lineHeight);
            }

            ToneLabel label;
            std::unique_ptr<markdown::MdTextView> md;
            bool dirty = true;   // the text or the style changed since the block last measured it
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

            /** Points every markdown run's links at the host (call at the top of update()). */
            void linkTargets (const RenderContext& ctx)
            {
                for (auto& run : runs)
                    run->setLinkTarget (ctx);
            }

        protected:
            /** Room kept free around the runs (the card family's border and padding); 0 for the plain text blocks. */
            int contentLeft = 0, contentRight = 0, contentTop = 0;

            int contentWidth (int width) const  { return std::max (1, width - contentLeft - contentRight); }

            /** After the runs' text or style changed: lay out again and tell the enclosing Stacks. */
            void changed()
            {
                resized();

                // An unchanged update asks nobody to measure again (Task 2.4 carried item 2): a run's text or style changed, or
                // the block's own geometry did (the card families set their margins before they call this).
                bool any = false;
                unsigned present = 0;

                for (auto& run : runs)
                {
                    any = any || run->dirty;
                    run->dirty = false;
                    present = present * 2 + (run->present ? 1u : 0u);
                }

                const std::array<int, 5> now { contentLeft, contentRight, contentTop, (int) present, bottomMargin };

                if (! any && measured == now)
                    return;

                measured = now;
                invalidatePreferredSize();
            }

            std::vector<std::unique_ptr<TextRun>> runs;

        private:
            int gap, bottomMargin;
            std::array<int, 5> measured { -1, -1, -1, -1, -1 };
        };

        juce::String textProp (const ComponentProps& p, const char* name)
        {
            return lang::toJsString (p.props[name]);   // number-safe: 5 shows "5", NaN shows "NaN"
        }

        // Card-slot prop injection (m5-rulings.md Ruling 10; reference research 23.2 and 19). A card block sets
        // RenderContext::cardSlot for a slot (RenderedComponent::adjustSlotContext); each function below returns the value the
        // slot forces on that kind of component, or `own` outside it. The injected value overrides the component's own prop and
        // reaches every descendant of the slot. In the composite footer only lists and buttons change (charts: Track 1).
        juce::String cardTextSize (const RenderContext& ctx, const juce::String& own)
        {
            return ctx.cardSlot == CardSlot::compositeBody || ctx.cardSlot == CardSlot::snippetRhs ? juce::String ("xs") : own;
        }

        juce::String cardListSize (const RenderContext& ctx, const juce::String& own)   // ListBlock, EntityList
        {
            return ctx.cardSlot == CardSlot::compositeBody || ctx.cardSlot == CardSlot::compositeFooter ? juce::String ("small") : own;
        }

        juce::String cardTagSize (const RenderContext& ctx, const juce::String& own)
        {
            return ctx.cardSlot == CardSlot::compositeBody ? juce::String ("sm") : own;
        }

        juce::String cardButtonSize (const RenderContext& ctx, const juce::String& own)
        {
            return ctx.cardSlot == CardSlot::compositeBody || ctx.cardSlot == CardSlot::compositeFooter ? juce::String ("small") : own;
        }

        /** The look's outline as a translucent wash of `ink`, as the reference's --openui-border-interactive is (ink at 12 %), so
            the border stays a line over any ground. An opaque outline does not: over a Table stripe (8 % ink on the window
            ground, 0xffdcdcdc) the light look's 0xffdddddd vanished (task 6p).

            EXACT FOR the ground least like the ink: white under dark ink, black under light ink. There the wash paints exactly
            the old opaque `outline` (light look: 0xffdddddd on white, alpha 0.133). Every ground between that one and the ink
            (the Panel's 0xffefefef, a sunk Card's 0xfff5f5f6, a stripe) gets a darker line than the opaque outline gave, so it is
            never fainter than before: on the Panel's ground 0xffcfcfcf, 1.36:1 where the opaque outline gave 1.18:1. A wash
            solved against any one darker ground would be fainter than the opaque outline on every lighter one. Falls back to
            the opaque outline when it does not lie between that ground and the ink. */
        juce::Colour buttonOutlineWash (juce::Colour outline, juce::Colour ink)
        {
            const auto level = [] (juce::Colour c) { return (c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue()) / 3.0f; };
            const auto paper = level (ink) < 0.5f ? 1.0f : 0.0f;
            const auto alpha = (paper - level (outline)) / (paper - level (ink));   // |paper - ink| >= 0.5: never a division by 0
            return alpha > 0.0f && alpha <= 1.0f ? ink.withAlpha (alpha) : outline;
        }

        /** A chevron button for the pager; paints its own arrow, so no icon is needed. */
        class TblPagerButton final : public juce::Button
        {
        public:
            TblPagerButton (const juce::String& title, bool pointsRight)  : juce::Button (title), right (pointsRight)
            {
                setTitle (title);
                setTooltip (title);
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto c = getLocalBounds().toFloat().getCentre();
                const auto dx = right ? -2.5f : 2.5f;
                juce::Path chevron;
                chevron.startNewSubPath (c.x + dx - (right ? -3.0f : 3.0f), c.y - 6.0f);
                chevron.lineTo (c.x + dx + (right ? 3.0f : -3.0f), c.y);
                chevron.lineTo (c.x + dx - (right ? -3.0f : 3.0f), c.y + 6.0f);
                g.setColour (findColour (juce::Label::textColourId).withMultipliedAlpha (isEnabled() ? (over ? 1.0f : 0.8f) : 0.3f));
                g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

        private:
            bool right;
        };

        constexpr float moCross = 4.5f;   // the arms of the X in MoCloseButton

        /** The X in the header. Paints its own cross, so no icon is needed. */
        class MoCloseButton final : public juce::Button
        {
        public:
            MoCloseButton()  : juce::Button ("Close")
            {
                setTitle ("Close");
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                const auto ink = findColour (juce::Label::textColourId);
                const auto c = getLocalBounds().toFloat().getCentre();

                if (over || down)
                {
                    g.setColour (buttonOutlineWash (findColour (juce::GroupComponent::outlineColourId), ink));
                    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::themeOf (*this).radiusSmall);   // a button's corner
                }

                juce::Path cross;
                cross.startNewSubPath (c.x - moCross, c.y - moCross);
                cross.lineTo (c.x + moCross, c.y + moCross);
                cross.startNewSubPath (c.x + moCross, c.y - moCross);
                cross.lineTo (c.x - moCross, c.y + moCross);
                g.setColour (ink);
                g.strokePath (cross, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                if (hasKeyboardFocus (false))
                    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), theme::themeOf (*this).radiusSmall, 1.5f);
            }
        };

        /** Sizes and places a TextRun's label at `width` from `top`, as TextBlock does (the line box centres the glyphs). */
        int dcPlace (TextRun& run, int x, int top, int width)
        {
            const auto height = run.heightAt (std::max (1, width));
            const auto pad = run.padding();
            run.label.setBorderSize ({ pad / 2, 0, pad - pad / 2, 0 });
            run.label.setBounds (x, top, std::max (1, width), height);
            return height;
        }
    }
}
