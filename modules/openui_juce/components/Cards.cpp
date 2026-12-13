#include "Standard.h"

// Card, Callout, TextCallout, Tag, TagBlock and IconText (Milestone 4, task 3). Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 3 to 7 (OpenUI react-ui 0.20.3). The unity build lists
// Layout.cpp and TextComponents.cpp first, so Card reuses the Stack's layout and the banners and IconText reuse
// TextBlock (they only add insets).
//
// CARD: a Stack that also paints. Variants: `card` (no padding, nothing painted), `clear` (padding 0 18), `sunk`
// (padding 18, a shaded fill and a 1 px border, corner radius 16). The reference's shadow is not drawn. Direction, gap,
// align, justify and wrap are the Stack's own props with the Stack's defaults (column, gap m, stretch); the reference
// report marks the gap default as "to verify" (schema m, stylesheet xl), and m is what is built. A Card always asks for
// the full width (the reference: width 100%, flex 1).
//
// CALLOUT / TEXTCALLOUT: a 2 px left border in the variant colour, padding 0 14 px (Callout) or 0 16 px (TextCallout), a
// heavy title and a default-weight description. Description markdown is Milestone 5; it is plain text here. Callout
// `error` has its OWN colour (design 6.1; the reference draws it with the warning colours) and an unknown variant is
// `info`; TextCallout's default is `neutral`. A Callout whose `visible` is bound to a `$variable` shows while the
// variable is true (or the string "true"), hides otherwise, and writes false to it 3000 ms after it became visible
// (the reference's useEffect). Unbound, it is always shown and never writes. The write is not made from update()
// (R11 rule 1) but from the countdown's timer, and a countdown that ends while the callout's own statement is still
// open waits for the close (R11 rule 2) and then writes from a 1 ms timer.
//
// TAG / TAGBLOCK: a pill. Heights sm 24, md 32, lg 36; horizontal padding 6, 8, 12; corner radius 6, 6, 8; text 12, 14,
// 14 px; an optional 14 px icon with 4 px to its right. Variants neutral, info, success, warning, danger. TagBlock
// wraps its tags (juce::FlexBox, gap 8) and treats a scalar as one tag. The colours are ours (design 6.1).
//
// ICONTEXT: a 36 x 36 icon box (corner radius 8, glyph 16 px) with a title and optional subtitle; horizontal: the text
// is to the right (gap 12), the box is 2 px down, the title is 14 px heavy; vertical: the text is under the box and the
// title is 16 px, heavy when `bold`. `iconSize` is accepted and ignored (the reference never passes it on). An unknown
// icon name draws an empty box, as the M3 Icon draws nothing. `filled` and `soft` are `neutral`. The reference's
// "bold false -> text-subtext, true -> highlight-text-number-subtext" is read as: bold sets the heavy weight in the
// vertical layout; the horizontal layout's title is always the heavy small style the report names.

namespace openui::render
{
    namespace
    {
        //======================================================================
        struct CdTone
        {
            juce::uint32 accent, fill, ink;   // banner border; pill and icon-box fill; text and glyph on that fill
        };

        constexpr CdTone cdNeutral { 0xff6b7280, 0xfff3f4f6, 0xff374151 };
        constexpr CdTone cdInfo    { 0xff2563eb, 0xffdbeafe, 0xff1e40af };
        constexpr CdTone cdSuccess { 0xff16a34a, 0xffdcfce7, 0xff166534 };
        constexpr CdTone cdWarning { 0xffd97706, 0xfffef3c7, 0xff92400e };
        constexpr CdTone cdDanger  { 0xffdc2626, 0xfffee2e2, 0xffb91c1c };
        constexpr CdTone cdInverted { 0xff111827, 0xff111827, 0xffffffff };

        const CdTone* cdToneNamed (const juce::String& name)
        {
            if (name == "neutral") return &cdNeutral;
            if (name == "info")    return &cdInfo;
            if (name == "success") return &cdSuccess;
            if (name == "warning") return &cdWarning;
            if (name == "danger")  return &cdDanger;

            return nullptr;
        }

        /** Callout: its own names; `error` is danger, an unknown name is info. */
        const CdTone& cdCalloutTone (const juce::String& variant)
        {
            if (variant == "error")
                return cdDanger;

            if (const auto* tone = cdToneNamed (variant))
                return *tone;

            return cdInfo;
        }

        const CdTone& cdTextCalloutTone (const juce::String& variant)
        {
            const auto* tone = cdToneNamed (variant);
            return tone != nullptr ? *tone : cdNeutral;
        }

        const CdTone& cdTagTone (const juce::String& variant)
        {
            const auto* tone = cdToneNamed (variant);
            return tone != nullptr ? *tone : cdNeutral;
        }

        int cdSizeIndex (const juce::String& size)
        {
            if (size == "sm") return 0;
            if (size == "lg") return 2;

            return 1;   // "md", unset or unknown
        }

        //======================================================================
        constexpr int cdBorderWidth = 2, cdCalloutPad = 14, cdTextCalloutPad = 16;
        constexpr int cdDefaultDismissMs = 3000;

        /** The two banners: a heavy title over a description, a border on the left. */
        class CdBanner : public TextBlock, public AccentColoured
        {
        public:
            juce::Colour accentColour() const override  { return juce::Colour ((tone != nullptr ? tone : &cdNeutral)->accent); }

            void paint (juce::Graphics& g) override
            {
                g.setColour (accentColour());
                g.fillRect (0, 0, cdBorderWidth, getHeight());
            }

        protected:
            explicit CdBanner (int sidePadding)
                : TextBlock ({ textBodyDefaultHeavy, textBodyDefault }, 0, 0)
            {
                contentLeft = cdBorderWidth + sidePadding;
                contentRight = sidePadding;
            }

            void setTexts (const ComponentProps& p)
            {
                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "description"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
            }

            void setTone (const CdTone& next, bool colourTitle)
            {
                if (tone == &next)
                    return;

                tone = &next;

                if (colourTitle)
                    runs[0]->label.setColour (juce::Label::textColourId, juce::Colour (next.ink));

                repaint();
            }

            const CdTone* tone = nullptr;   // none until the first update, so that one sets the title's ink (ledger 43)
        };

        //======================================================================
        class CdCallout final : public CdBanner, public CalloutControl, private juce::Timer
        {
        public:
            CdCallout()  : CdBanner (cdCalloutPad) {}

            ~CdCallout() override  { stopTimer(); }

            void setDismissDelayMs (int milliseconds) override
            {
                dismissMs = std::max (1, milliseconds);

                if (armed && ! pending)
                    startTimer (dismissMs);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                runtime = ctx.runtime;
                statementOpen = ctx.statementOpen;
                const auto binding = p.bindings.find ("visible");
                boundVar = binding != p.bindings.end() ? binding->second : juce::String();
                const auto value = p.props["visible"];
                const bool truthy = (value.isBool() && (bool) value) || (value.isString() && value.toString() == "true");
                shown = boundVar.isEmpty() || truthy;

                setTone (cdCalloutTone (textProp (p, "variant")), true);
                setTexts (p);
                setVisible (shown);
                countdown (shown && boundVar.isNotEmpty());
                changed();
            }

            int getPreferredHeight (int width) override    { return shown ? TextBlock::getPreferredHeight (width) : 0; }
            int getPreferredWidth (int maxWidth) override  { return shown ? TextBlock::getPreferredWidth (maxWidth) : 0; }

            /** The parent makes a child visible when it mounts it, after update() has hidden it: hide it again here. */
            void resized() override
            {
                setVisible (shown);
                TextBlock::resized();
            }

        private:
            /** `running`: the callout is bound and shown, so it dismisses itself `dismissMs` after it appeared. */
            void countdown (bool running)
            {
                if (! running)
                {
                    armed = pending = false;
                    stopTimer();
                }
                else if (! armed)
                {
                    armed = true;
                    startTimer (dismissMs);
                }
                else if (pending && ! statementOpen)
                {
                    startTimer (1);   // the statement closed: the held dismissal is written from the timer, not from update()
                }
            }

            void timerCallback() override
            {
                stopTimer();

                if (statementOpen)
                {
                    pending = true;   // R11 rule 2: not under a half-written binding; update() will start the write on close
                    return;
                }

                pending = false;

                if (runtime != nullptr && boundVar.isNotEmpty())
                {
                    auto* rt = runtime;   // copies first: nothing of this component is touched after the write
                    const auto var = boundVar;
                    rt->setState (var, false);
                }
            }

            lang::Runtime* runtime = nullptr;
            juce::String boundVar;
            int dismissMs = cdDefaultDismissMs;
            bool shown = true, armed = false, pending = false, statementOpen = false;
        };

        class CdTextCallout final : public CdBanner
        {
        public:
            CdTextCallout()  : CdBanner (cdTextCalloutPad) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                setTone (cdTextCalloutTone (textProp (p, "variant")), false);
                setTexts (p);
                changed();
            }
        };

        //======================================================================
        constexpr int cdSunkPad = 18, cdClearPad = 18, cdSunkRadius = 16;
        constexpr juce::uint32 cdSunkFill = 0xfff5f5f6, cdSunkBorder = 0xffe5e7eb;

        class CdCard final : public LayoutStackComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                LayoutStackComponent::update (p, ctx);
                const auto next = p.props["variant"].toString();

                if (next == variant)
                    return;

                variant = next;
                padX = variant == "sunk" ? cdSunkPad : variant == "clear" ? cdClearPad : 0;
                padY = variant == "sunk" ? cdSunkPad : 0;
                repaint();
                resized();
                invalidatePreferredSize();
            }

            void paint (juce::Graphics& g) override
            {
                if (variant != "sunk")
                    return;

                const auto area = getLocalBounds().toFloat().reduced (0.5f);
                g.setColour (juce::Colour (cdSunkFill));
                g.fillRoundedRectangle (area, (float) cdSunkRadius);
                g.setColour (juce::Colour (cdSunkBorder));
                g.drawRoundedRectangle (area, (float) cdSunkRadius, 1.0f);
            }

            void resized() override
            {
                if (getWidth() <= 0)
                    return;

                const auto inner = getLocalBounds().reduced (padX, padY);
                const auto kids = liveChildren();
                const auto outcome = layoutStack (spec, kids, inner.getWidth(), inner.getHeight());

                for (size_t i = 0; i < kids.size(); ++i)
                    kids[i]->setBounds (outcome.bounds[i].translated (inner.getX(), inner.getY()));
            }

            int getPreferredHeight (int width) override
            {
                if (width <= 0)
                    return 0;

                return layoutStack (spec, liveChildren(), std::max (1, width - 2 * padX), 0).contentHeight + 2 * padY;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }   // width 100%

        private:
            juce::String variant;
            int padX = 0, padY = 0;
        };

        //======================================================================
        constexpr int cdTagHeights[]      = { 24, 32, 36 };
        constexpr int cdTagPadding[]      = { 6, 8, 12 };
        constexpr float cdTagRadius[]     = { 6.0f, 6.0f, 8.0f };
        constexpr float cdTagTextPixels[] = { 12.0f, 14.0f, 14.0f };
        constexpr int cdTagIconPixels = 14, cdTagIconGap = 4, cdTagGap = 8;

        /** One pill: the whole of a Tag, and one tag of a TagBlock. */
        class CdPill final : public juce::Component
        {
        public:
            CdPill()  { setInterceptsMouseClicks (false, false); }

            void set (const juce::String& newText, int newSize, const CdTone& newTone, const juce::String& iconName)
            {
                if (iconName != shownIcon || &newTone != tone)
                {
                    shownIcon = iconName;
                    icon = IconSet::find (iconName);

                    if (icon != nullptr)
                        IconSet::tint (*icon, juce::Colour (newTone.ink));
                }

                if (newText != text || newSize != size)
                {
                    text = newText;
                    size = newSize;
                    font = textFontFor ({ cdTagTextPixels[(size_t) size], false, 1.0f });
                }

                tone = &newTone;
                repaint();
            }

            int height() const  { return cdTagHeights[size]; }

            int naturalWidth() const
            {
                const auto textWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, text));
                return 2 * cdTagPadding[size] + textWidth + (icon != nullptr ? cdTagIconPixels + cdTagIconGap : 0) + 1;
            }

            juce::Colour fill() const  { return juce::Colour (tone->fill); }

            void paint (juce::Graphics& g) override
            {
                g.setColour (fill());
                g.fillRoundedRectangle (getLocalBounds().toFloat(), cdTagRadius[size]);
                auto area = getLocalBounds().reduced (cdTagPadding[size], 0);

                if (icon != nullptr)
                {
                    const auto box = area.removeFromLeft (cdTagIconPixels).withSizeKeepingCentre (cdTagIconPixels, cdTagIconPixels);
                    icon->drawWithin (g, box.toFloat(), juce::RectanglePlacement::centred, 1.0f);
                    area.removeFromLeft (cdTagIconGap);
                }

                g.setColour (juce::Colour (tone->ink));
                g.setFont (font);
                g.drawText (text, area, juce::Justification::centredLeft, true);
            }

        private:
            juce::String text, shownIcon;
            int size = 1;
            const CdTone* tone = &cdNeutral;
            juce::Font font = textFontFor ({ cdTagTextPixels[1], false, 1.0f });
            std::unique_ptr<juce::Drawable> icon;
        };

        juce::String cdIconNameOf (const juce::var& iconProp)
        {
            const auto* icon = lang::asComponent (iconProp);   // null for no icon, or for anything that is not an Icon(...)
            return icon != nullptr ? lang::toJsString (icon->getProperty ("name")) : juce::String();
        }

        class CdTag final : public RenderedComponent, public AccentColoured
        {
        public:
            CdTag()  { addAndMakeVisible (pill); }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto& tone = cdTagTone (textProp (p, "variant"));
                const auto size = cdSizeIndex (textProp (p, "size"));
                pill.set (textProp (p, "text"), size, tone, cdIconNameOf (p.props["icon"]));
                resized();
                invalidatePreferredSize();
            }

            void resized() override  { pill.setBounds (0, 0, std::min (getWidth(), pill.naturalWidth()), pill.height()); }

            int getPreferredHeight (int) override  { return pill.height(); }
            int getPreferredWidth (int maxWidth) override  { return std::min (pill.naturalWidth(), std::max (0, maxWidth)); }

            juce::Colour accentColour() const override  { return pill.fill(); }

        private:
            CdPill pill;
        };

        //======================================================================
        class CdTagBlock final : public RenderedComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext&) override
            {
                juce::StringArray names;

                if (const auto* list = p.props["tags"].getArray())
                {
                    for (const auto& item : *list)
                        names.add (lang::toJsString (item));
                }
                else if (! p.props["tags"].isVoid())
                {
                    names.add (lang::toJsString (p.props["tags"]));   // `asArray`: a scalar is one tag
                }

                while ((int) pills.size() > names.size())
                    pills.pop_back();

                while ((int) pills.size() < names.size())
                {
                    pills.push_back (std::make_unique<CdPill>());
                    addAndMakeVisible (*pills.back());
                }

                const auto size = cdSizeIndex (textProp (p, "size"));

                for (size_t i = 0; i < pills.size(); ++i)
                    pills[i]->set (names[(int) i], size, cdNeutral, {});

                resized();
                invalidatePreferredSize();
            }

            void resized() override
            {
                int total = 0;
                const auto spots = flow (getWidth(), total);

                for (size_t i = 0; i < pills.size(); ++i)
                    pills[i]->setBounds (spots[i]);
            }

            int getPreferredHeight (int width) override
            {
                int total = 0;
                flow (width, total);
                return total;
            }

            int getPreferredWidth (int maxWidth) override
            {
                int natural = cdTagGap * std::max (0, (int) pills.size() - 1);

                for (const auto& pill : pills)
                    natural += pill->naturalWidth();

                return std::min (natural, std::max (0, maxWidth));
            }

        private:
            /** Where each pill goes at `width`, wrapping; `total` is the height of all rows (no trailing gap). */
            std::vector<juce::Rectangle<int>> flow (int width, int& total) const
            {
                std::vector<juce::Rectangle<int>> spots (pills.size());
                total = 0;

                if (pills.empty() || width <= 0)
                    return spots;

                juce::FlexBox box;
                box.flexDirection = juce::FlexBox::Direction::row;
                box.flexWrap = juce::FlexBox::Wrap::wrap;
                box.alignContent = juce::FlexBox::AlignContent::flexStart;
                box.justifyContent = juce::FlexBox::JustifyContent::flexStart;

                for (const auto& pill : pills)
                {
                    juce::FlexItem item;
                    item.width = (float) std::min (pill->naturalWidth(), width);
                    item.height = (float) pill->height();
                    item.margin.right = (float) cdTagGap;
                    item.margin.bottom = (float) cdTagGap;
                    box.items.add (item);
                }

                // The margin after the last item of a line is spent too, so lay out one gap wider than the space.
                box.performLayout (juce::Rectangle<float> (0.0f, 0.0f, (float) (width + cdTagGap), 1.0e6f));

                for (size_t i = 0; i < pills.size(); ++i)
                {
                    spots[i] = box.items.getReference ((int) i).currentBounds.toNearestInt();
                    total = std::max (total, spots[i].getBottom());
                }

                return spots;
            }

            std::vector<std::unique_ptr<CdPill>> pills;
        };

        //======================================================================
        constexpr int cdIconBox = 36, cdIconGlyph = 16, cdIconTextGap = 12, cdIconBoxDrop = 2;
        constexpr float cdIconBoxRadius = 8.0f;
        constexpr CdTone cdIconNeutral { 0xff6b7280, 0xffe9ebee, 0xff111827 };

        const CdTone& cdIconTone (const juce::String& variant)
        {
            if (variant == "inverted")
                return cdInverted;

            if (variant == "info" || variant == "success" || variant == "warning" || variant == "danger")
                return *cdToneNamed (variant);

            return cdIconNeutral;   // "neutral", "filled", "soft", unset or unknown
        }

        class CdIconBox final : public juce::Component
        {
        public:
            CdIconBox()  { setInterceptsMouseClicks (false, false); }

            void set (const juce::String& iconName, const CdTone& newTone)
            {
                if (iconName == shownIcon && &newTone == tone)
                    return;

                shownIcon = iconName;
                tone = &newTone;
                icon = IconSet::find (iconName);

                if (icon != nullptr)
                    IconSet::tint (*icon, juce::Colour (newTone.ink));

                repaint();
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (juce::Colour (tone->fill));
                g.fillRoundedRectangle (getLocalBounds().toFloat(), cdIconBoxRadius);

                if (icon != nullptr)
                    icon->drawWithin (g, getLocalBounds().withSizeKeepingCentre (cdIconGlyph, cdIconGlyph).toFloat(),
                                      juce::RectanglePlacement::centred, 1.0f);
            }

        private:
            juce::String shownIcon;
            const CdTone* tone = &cdIconNeutral;
            std::unique_ptr<juce::Drawable> icon;
        };

        class CdIconText final : public TextBlock
        {
        public:
            CdIconText()  : TextBlock ({ textBodySmHeavy, textBodySm }, 0, 0)
            {
                addAndMakeVisible (box);
            }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                vertical = textProp (p, "layout") == "vertical";
                const bool bold = (bool) p.props["bold"];
                const TextStyle titleStyle { vertical ? 16.0f : 14.0f, bold || ! vertical, 1.5f };
                const TextStyle subtitleStyle { 14.0f, false, 1.5f };

                if (! runs[0]->hasStyle (titleStyle))     runs[0]->setStyle (titleStyle);
                if (! runs[1]->hasStyle (subtitleStyle))  runs[1]->setStyle (subtitleStyle);

                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "subtitle"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                runs[1]->label.setTone (std::nullopt, 0.6f);
                box.set (cdIconNameOf (p.props["icon"]), cdIconTone (textProp (p, "iconVariant")));

                contentLeft = vertical ? 0 : cdIconBox + cdIconTextGap;
                contentTop = vertical ? cdIconBox + cdIconTextGap : 0;

                changed();
            }

            void resized() override
            {
                TextBlock::resized();
                box.setBounds (0, vertical ? 0 : cdIconBoxDrop, cdIconBox, cdIconBox);
            }

            int getPreferredHeight (int width) override
            {
                const auto text = TextBlock::getPreferredHeight (width);
                return vertical ? std::max (cdIconBox, text) : std::max (cdIconBoxDrop + cdIconBox, text);
            }

            int getPreferredWidth (int maxWidth) override
            {
                return std::min (std::max (cdIconBox, TextBlock::getPreferredWidth (maxWidth)), std::max (0, maxWidth));
            }

        private:
            CdIconBox box;
            bool vertical = false;
        };
    }

    void registerCardComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Card", { "children" }, [] { return std::make_unique<CdCard>(); }));
        registry.add (standardComponent ("Callout", {}, [] { return std::make_unique<CdCallout>(); }));
        registry.add (standardComponent ("TextCallout", {}, [] { return std::make_unique<CdTextCallout>(); }));
        registry.add (standardComponent ("Tag", {}, [] { return std::make_unique<CdTag>(); }));
        registry.add (standardComponent ("TagBlock", {}, [] { return std::make_unique<CdTagBlock>(); }));
        registry.add (standardComponent ("IconText", {}, [] { return std::make_unique<CdIconText>(); }));
    }
}
