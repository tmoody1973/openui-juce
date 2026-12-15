#include "CardBlockLayout.h"

// ContextCardItem / ContextCardBlock, CompositeCardItem / CompositeCardBlock, VisualCardItem / VisualCardBlock (Task 3.6; research sections
// 22 and 23). Each item is a CardItemBase (clickable, keyboard, focus ring, the block's action) with its own layout:
//   Context:   title (a string, or a Tag) over a heavy plain-text body, 12 px padding, no border; a cover image under a 40% overlay.
//   Composite: header, body stack, then a footer (price over button) pinned to the bottom; 12 px padding and a 1 px border.
//   Visual:    a cover image under a vertical gradient, the tag top left, a body panel pinned to the bottom, min height 280.
// Context's body is plain text here; inline Markdown arrives at Merge 2.
// Looks from the reference (m5-rulings-cards.md Ruling 11): the Visual gradient over any background; a Tag over a picture is a dark pill with a
// 2 px backdrop blur; a clickable card scales to 0.995 on hover (CardItemBase), the Visual picture zooms to 1.04 and the resting shadows
// (Composite shadow-m, Visual shadow-s) are drawn by the block.

namespace openui::render::cards
{
    namespace
    {
        constexpr int cvCtxInset = 12, cvCtxGap = 18, cvCtxTopMin = 24, cvCtxChevron = 16, cvCtxChevronGap = 8;
        constexpr int cvCompInset = 13, cvCompGap = 12, cvCompBodyGap = 12, cvCompFooterGap = 8;   // 12 px padding + 1 px border
        constexpr int cvVisMinHeight = 280, cvVisInset = 12, cvVisTopMin = 24, cvVisChevron = 16, cvVisPadX = 10, cvVisPadY = 8;
        constexpr float cvBlurRadius = 2.0f, cvZoom = 1.04f;   // blur(2px); .openui-visual-card--clickable:hover::before. radius-ok: a blur sigma
        constexpr int cvBlurMargin = 4;                                          // the blur reads this far past the area it is drawn in
        constexpr float cvCtxOverlayLight = 0.5f, cvCtxOverlayDark = 0.6f, cvCtxTitleOnImage = 0.6f, cvVisChipAlpha = 0.4f, cvVisGradTop = 0.12f, cvVisGradBottom = 0.56f;

        std::vector<RenderedComponent*> cvLive (const std::vector<juce::Component::SafePointer<juce::Component>>& list)
        {
            std::vector<RenderedComponent*> out;

            for (const auto& m : list)
                if (m != nullptr)
                    if (auto* r = dynamic_cast<RenderedComponent*> (m.getComponent()))
                        out.push_back (r);

            return out;
        }

        int cvStackHeight (const std::vector<RenderedComponent*>& list, int width, int gap)
        {
            int h = 0;

            for (auto* c : list)
                h += (h > 0 ? gap : 0) + c->getPreferredHeight (width);

            return h;
        }

        /** Places `list` one under the other from `y`, full width; returns the y after the last. */
        int cvPlaceStack (const std::vector<RenderedComponent*>& list, int x, int y, int width, int gap)
        {
            for (auto* c : list)
            {
                const int h = c->getPreferredHeight (width);
                c->setBounds (x, y, width, h);
                y += h + gap;
            }

            return y;
        }

        juce::var cvStr (const juce::var& v)  { return v.isString() && v.toString().isNotEmpty() ? v : juce::var(); }

        /** The picture (when decoded) inside `shape`, drawn into `imageBox`, then the black wash that runs from alpha `top` (at the top edge of
            `box`) to `bottom`. The Visual card paints the wash with no picture at all (its ::after is unconditional). */
        void cvPaintCover (juce::Graphics& g, const theme::Tokens& t, const ImPicture& picture, const juce::Path& shape,
                           juce::Rectangle<float> box, juce::Rectangle<float> imageBox, float top, float bottom)
        {
            juce::Graphics::ScopedSaveState keep (g);

            if (! g.reduceClipRegion (shape))
                return;

            if (picture.state() == ImPicture::State::shown)
                g.drawImage (picture.picture(), imageBox, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);

            g.setGradientFill (juce::ColourGradient (t.display.withAlpha (top), box.getX(), box.getY(),
                                                     t.display.withAlpha (bottom), box.getX(), box.getBottom(), false));
            g.fillRect (box);
        }

        /** `backdrop-filter: blur(2px)` under a pill: what `source` paints behind `area`, blurred, drawn inside the pill's rounded shape. Kept as an
            image until `stamp` or the area changes (a resize, a new picture, a theme, the hover zoom). The source is read `cvBlurMargin` px past the
            area so the blur does not darken the pill's edge. */
        struct CvBackdropBlur
        {
            void paint (juce::Graphics& g, juce::Rectangle<int> area, float corner, const juce::String& stamp,
                        const std::function<void (juce::Graphics&)>& source)
            {
                if (area.isEmpty())
                    return;

                const auto wide = area.expanded (cvBlurMargin);
                const auto wanted = stamp + wide.toString();

                if (wanted != key || ! image.isValid())
                {
                    image = juce::Image (juce::Image::ARGB, wide.getWidth(), wide.getHeight(), true);
                    juce::Graphics ig (image);
                    ig.addTransform (juce::AffineTransform::translation ((float) -wide.getX(), (float) -wide.getY()));
                    source (ig);
                    // The software kernel, not Image::applyGaussianBlurEffect: on macOS the native one swaps red and blue in an ARGB copy (measured, CardLook).
                    juce::ImageConvolutionKernel kernel (2 * cvBlurMargin + 1);
                    kernel.createGaussianBlur (cvBlurRadius);   // sigma 2, as CSS blur(2px)
                    kernel.applyToImage (image, image.createCopy(), image.getBounds());
                    key = wanted;
                }

                juce::Path shape;
                shape.addRoundedRectangle (area.toFloat(), corner);
                juce::Graphics::ScopedSaveState keep (g);

                if (g.reduceClipRegion (shape))
                    g.drawImageAt (image, wide.getX(), wide.getY());
            }

            juce::Image image;
            juce::String key;
        };

        juce::String cvStamp (const ImPicture& picture, const theme::Tokens& t, float scale, float top, float bottom)
        {
            return juce::String::toHexString ((juce::pointer_sized_int) picture.picture().getPixelData().get()) + "|" + t.display.toString()
                 + "|" + juce::String (scale) + "|" + juce::String (top) + "|" + juce::String (bottom);
        }
    }

    //==========================================================================
    class ContextCardItem final : public CardItemBase
    {
    public:
        ContextCardItem()
        {
            addAndMakeVisible (titleRun.label);
            bodyRun.useMarkdown (markdown::MdProfile::inlineOnly);   // the body is inline Markdown; the title stays plain (before any setText)
            addAndMakeVisible (bodyRun.label);
            picture.onStateChanged = [this] { applyInk(); repaint(); };
        }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            takeContext (ctx);
            bodyRun.setLinkTarget (ctx);
            idVar = p.props["id"].isString() ? p.props["id"] : juce::var();
            const auto& title = p.props["title"];
            titleVar = title.isString() ? cvStr (title) : cvStr (cardStringProp (title, "text"));
            bodyVar = cvStr (p.props["body"]);
            bgColor = cvStr (p.props["bgColor"]);
            bgSrc = cvStr (p.props["bgImageSrc"]);
            bgAlt = cvStr (p.props["bgImageAlt"]);
            titleRun.setText (title.isString() ? title.toString() : juce::String());
            titleRun.present = titleRun.text.isNotEmpty();
            bodyRun.setText (bodyVar.toString());
            bodyRun.present = bodyRun.text.isNotEmpty();
            picture.show (bgSrc.toString(), ctx.services, imSrcSettled (ctx));
            applyInk();
            resized();
            repaint();
            invalidatePreferredSize();
        }

        void adjustSlotContext (const juce::String&, RenderContext& ctx) override
        {
            ctx.cardSlot = bgSrc.isString() ? CardSlot::overImage : CardSlot::none;   // variant-image: the Tag is a dark pill with light text
        }

        void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
        {
            mountSlot (tagMounted, children);
            resized();
            invalidatePreferredSize();
        }

        int getPreferredHeight (int width) override
        {
            const int inner = std::max (0, width - 2 * cvCtxInset);
            const bool top = showsTop();
            const bool body = bodyRun.present;
            int h = 2 * cvCtxInset;

            if (top)           h += topHeight (inner);
            if (top && body)   h += cvCtxGap;
            if (body)          h += bodyRun.heightAt (inner);
            if (! top && ! body)  h += cvCtxTopMin;

            return h;
        }

        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        void resized() override
        {
            const auto inner = getLocalBounds().reduced (cvCtxInset);
            const bool top = showsTop();
            const int avail = topAvailable (inner.getWidth());
            titleRun.label.setVisible (titleRun.present);
            bodyRun.label.setVisible (bodyRun.present);

            if (titleRun.present)
            {
                const int h = titleRun.heightAt (avail);
                titleRun.label.setBorderSize ({ titleRun.padding() / 2, 0, titleRun.padding() - titleRun.padding() / 2, 0 });
                titleRun.label.setBounds (inner.getX(), inner.getY(), avail, h);
            }

            if (auto* tag = firstTag())
                tag->setBounds (inner.getX(), inner.getY(), std::min (tag->getPreferredWidth (avail), avail), tag->getPreferredHeight (avail));

            if (bodyRun.present)
            {
                const int h = bodyRun.heightAt (inner.getWidth());
                bodyRun.label.setBorderSize ({ bodyRun.padding() / 2, 0, bodyRun.padding() - bodyRun.padding() / 2, 0 });
                bodyRun.label.setBounds (inner.getX(), top ? inner.getBottom() - h : inner.getY(), inner.getWidth(), h);   // space-between
            }
        }

        void lookAndFeelChanged() override  { CardItemBase::lookAndFeelChanged(); applyInk(); }
        void parentHierarchyChanged() override  { CardItemBase::parentHierarchyChanged(); applyInk(); }

        bool imageShown() const  { return picture.state() == ImPicture::State::shown; }   // the picture is decoded (drawing, the blur behind the Tag)
        bool hasImage() const  { return bgSrc.isString(); }                                // the image variant: ink, overlay, Tag

    protected:
        void addContext (juce::DynamicObject& o) const override
        {
            cardSetIfSet (o, "itemTitle", titleVar);
            cardSetIfSet (o, "itemBody", bodyVar);
            cardSetIfSet (o, "itemBgColor", bgColor);
            cardSetIfSet (o, "itemBgImageSrc", bgSrc);
            cardSetIfSet (o, "itemBgImageAlt", bgAlt);
        }

        juce::Rectangle<int> chevronBox() const override
        {
            const auto inner = getLocalBounds().reduced (cvCtxInset);
            return { inner.getRight() - cvCtxChevron, inner.getY() + (cvCtxTopMin - cvCtxChevron) / 2, cvCtxChevron, cvCtxChevron };
        }

        void paintBackground (juce::Graphics& g, const theme::Tokens& t) override
        {
            const auto box = getLocalBounds().toFloat();
            juce::Path shape;
            shape.addRoundedRectangle (box, t.radiusLarge);
            // highlight-subtle when static; highlight when clickable or bgColor "gray" (--variant-gray overrides --static)
            g.setColour (clickable() || bgColor.toString() == "gray" ? t.field : t.panel);
            g.fillPath (shape);

            if (hasImage())   // the variant follows the source, as the reference's `variant = backgroundImage ? "image" : bgColor` does: the overlay is there before the picture is
            {
                // --openui-overlay is 0.6 on a dark ground; on a light one the reference's 0.4 leaves the 60% title at 4.09:1 over the canned test
                // picture, so it is 0.5 here (4.53:1), a deviation recorded in m5-rulings-cards.md
                const float overlay = t.dark ? cvCtxOverlayDark : cvCtxOverlayLight;

                if (! imageShown())   // pending or failed: a dark placeholder ground, so the light ink never sits on the light panel
                {
                    g.setColour (t.display);
                    g.fillPath (shape);
                }

                cvPaintCover (g, t, picture, shape, box, box, overlay, overlay);   // draws the picture only once it has decoded

                if (auto* tag = firstTag(); tag != nullptr && imageShown())
                    tagBlur.paint (g, tag->getBounds(), (float) tag->getHeight() * 0.5f, cvStamp (picture, t, 1.0f, overlay, overlay),
                                   [&] (juce::Graphics& ig) { cvPaintCover (ig, t, picture, shape, box, box, overlay, overlay); });
            }
        }

        juce::Colour chevronColour() const override
        {
            const auto& t = theme::themeOf (*this);
            return hasImage() ? t.displayInk : t.ink.withAlpha (0.7f);
        }

    private:
        RenderedComponent* firstTag() const
        {
            return cardFirstLive (tagMounted);
        }

        bool showsTop() const  { return titleRun.present || firstTag() != nullptr; }
        int topAvailable (int inner) const  { return std::max (0, inner - (clickable() ? cvCtxChevron + cvCtxChevronGap : 0)); }

        int topHeight (int inner)
        {
            const int avail = topAvailable (inner);
            int h = titleRun.present ? titleRun.heightAt (avail) : 0;

            if (auto* tag = firstTag())
                h = std::max (h, tag->getPreferredHeight (avail));

            return std::max (cvCtxTopMin, h);
        }

        /** White on a picture (re-derived on every look change: a fixed colour would go stale), else the theme's own inks. */
        void applyInk()
        {
            if (hasImage())
            {
                const auto& t = theme::themeOf (*this);
                const auto ink = t.displayInk;
                // .openui-context-card--variant-image .title-text { opacity: .6 } is a soft look; high contrast takes the full ink
                titleRun.label.setTone (t.highContrast ? ink : ink.withMultipliedAlpha (cvCtxTitleOnImage));
                bodyRun.label.setTone (ink);
            }
            else
            {
                titleRun.label.setSecondary();
                bodyRun.label.clearTone();
            }
        }

        CvBackdropBlur tagBlur;
        TextRun titleRun { textBodySm }, bodyRun { textBodyDefaultHeavy };
        ImPicture picture { nullptr, true, false };   // only its loading and its decoded image are used; the card paints it
        std::vector<juce::Component::SafePointer<juce::Component>> tagMounted;
        juce::var bodyVar, bgColor, bgSrc, bgAlt;
    };

    //==========================================================================
    class CompositeCardItem final : public CardItemBase
    {
    public:
        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            takeContext (ctx);
            idVar = p.props["id"].isString() ? p.props["id"] : juce::var();
            const auto& header = p.props["header"];
            headerTitle = cvStr (cardFirstString (cardStringProp (header, "title"), cardStringProp (header, "value")));
            headerSubtitle = cvStr (cardFirstString (cardStringProp (header, "subtitle"), cardStringProp (header, "subtext")));
            headerAlt = cvStr (cardStringProp (header, "alt"));
            titleVar = headerTitle.isString() ? headerTitle : headerAlt;
            bodyCount = p.props["body"].getArray() != nullptr ? p.props["body"].getArray()->size() : 0;
            const auto* footerObject = p.props["footer"].getDynamicObject();
            footerPrice = footerObject != nullptr ? cvStr (cardRawProp (footerObject->getProperty ("price"), "value")) : juce::var();
            footerButton = footerObject != nullptr ? cvStr (cardRawProp (footerObject->getProperty ("button"), "label")) : juce::var();
            resized();
            repaint();
            invalidatePreferredSize();
        }

        void adjustSlotContext (const juce::String& slot, RenderContext& ctx) override
        {
            ctx.cardSlot = slot == "body" ? CardSlot::compositeBody : slot == "footer" ? CardSlot::compositeFooter : CardSlot::none;
        }

        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            mountSlot (slot == "header" ? headerMounted : slot == "body" ? bodyMounted : footerMounted, children);
            resized();
            invalidatePreferredSize();
        }

        bool chevronShown() const override  { return false; }
        std::optional<ShadowSize> restingShadow() const override  { return ShadowSize::medium; }   // .openui-composite-card--clickable { box-shadow: var(--openui-shadow-m) }

        int getPreferredHeight (int width) override
        {
            const int inner = std::max (0, width - 2 * cvCompInset);
            int h = 2 * cvCompInset, sections = 0;

            for (const int s : { headerHeight (inner), cvStackHeight (cvLive (bodyMounted), inner, cvCompBodyGap), footerHeight (inner) })
                if (s > 0)
                    h += (sections++ > 0 ? cvCompGap : 0) + s;

            return h;
        }

        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        void resized() override
        {
            const auto inner = getLocalBounds().reduced (cvCompInset);
            int y = inner.getY();

            for (auto* h : cvLive (headerMounted))
            {
                const int height = h->getPreferredHeight (inner.getWidth());
                h->setBounds (inner.getX(), y, inner.getWidth(), height);
                y += height + cvCompGap;
            }

            cvPlaceStack (cvLive (bodyMounted), inner.getX(), y, inner.getWidth(), cvCompBodyGap);
            const auto parts = footerParts();
            cvPlaceStack (parts, inner.getX(), inner.getBottom() - footerHeight (inner.getWidth()), inner.getWidth(), cvCompFooterGap);   // margin-top auto
        }

    protected:
        void addContext (juce::DynamicObject& o) const override
        {
            cardSetIfSet (o, "itemHeaderTitle", headerTitle);
            cardSetIfSet (o, "itemHeaderSubtitle", headerSubtitle);
            cardSetIfSet (o, "itemHeaderAlt", headerAlt);
            o.setProperty ("itemBodyCount", bodyCount);
            cardSetIfSet (o, "itemFooterPrice", footerPrice);
            cardSetIfSet (o, "itemFooterButtonLabel", footerButton);
        }

        juce::Rectangle<int> chevronBox() const override  { return {}; }

        void paintBackground (juce::Graphics& g, const theme::Tokens& t) override
        {
            const auto box = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (clickable() ? t.panel : t.ground);   // foreground when clickable, sunk-light when static
            g.fillRoundedRectangle (box, t.radiusLarge);
            g.setColour (clickable() ? theme::secondaryInkOf (*this) : t.border);   // a clickable card has the stronger border
            g.drawRoundedRectangle (box, t.radiusLarge, 1.0f);
        }

    private:
        int headerHeight (int width) const  { return cvStackHeight (cvLive (headerMounted), width, 0); }
        int footerHeight (int width) const  { return cvStackHeight (footerParts(), width, cvCompFooterGap); }

        static bool cvHasButton (const juce::Component& c)
        {
            if (dynamic_cast<const juce::Button*> (&c) != nullptr)
                return true;

            for (auto* child : c.getChildren())
                if (cvHasButton (*child))
                    return true;

            return false;
        }

        /** The footer's components, the price above the button. A mounted child is the button when it holds a juce::Button, so a child the
            reconciler refused (a duplicate reference) cannot shift the others into the wrong place. */
        std::vector<RenderedComponent*> footerParts() const
        {
            std::vector<RenderedComponent*> parts, buttons;

            for (auto* c : cvLive (footerMounted))
                (cvHasButton (*c) ? buttons : parts).push_back (c);

            parts.insert (parts.end(), buttons.begin(), buttons.end());
            return parts;
        }

        std::vector<juce::Component::SafePointer<juce::Component>> headerMounted, bodyMounted, footerMounted;
        juce::var headerTitle, headerSubtitle, headerAlt, footerPrice, footerButton;
        int bodyCount = 0;
    };

    //==========================================================================
    class VisualCardItem final : public CardItemBase
    {
    public:
        VisualCardItem()  { picture.onStateChanged = [this] { repaint(); }; }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            takeContext (ctx);
            idVar = p.props["id"].isString() ? p.props["id"] : juce::var();
            tagText = cvStr (cardStringProp (p.props["tag"], "text"));
            bodyValue = cvStr (cardStringProp (p.props["body"], "value"));
            bodySubtext = cvStr (cardStringProp (p.props["body"], "subtext"));
            titleVar = bodyValue.isString() ? bodyValue : tagText;
            bgSrc = cvStr (p.props["bgImageSrc"]);
            bgAlt = cvStr (p.props["bgImageAlt"]);
            picture.show (bgSrc.toString(), ctx.services, imSrcSettled (ctx));
            resized();
            repaint();
            invalidatePreferredSize();
        }

        void adjustSlotContext (const juce::String& slot, RenderContext& ctx) override
        {
            ctx.cardSlot = slot == "tag" ? CardSlot::overImage : CardSlot::none;   // `__tag .openui-tag`: a dark pill, size sm, always
        }

        std::optional<ShadowSize> restingShadow() const override  { return ShadowSize::small; }   // .openui-visual-card--clickable { box-shadow: var(--openui-shadow-s) }
        float coverScale() const override  { return isHovered() && clickable() ? cvZoom : 1.0f; }

        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            mountSlot (slot == "tag" ? tagMounted : bodyMounted, children);
            resized();
            invalidatePreferredSize();
        }

        int getPreferredHeight (int width) override
        {
            return std::max (cvVisMinHeight, cvVisInset + cvVisTopMin + cvVisInset + panelHeight (width) + cvVisInset);
        }

        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        void resized() override
        {
            const int width = getWidth();
            const int avail = std::max (0, width - 2 * cvVisInset - (clickable() ? cvVisTopMin + cvVisInset : 0));

            for (auto* tag : cvLive (tagMounted))
            {
                const int h = tag->getPreferredHeight (avail);
                tag->setBounds (cvVisInset, cvVisInset + (cvVisTopMin - h) / 2, std::min (tag->getPreferredWidth (avail), avail), h);
            }

            panel = {};

            if (auto* body = firstBody())
            {
                const int h = panelHeight (width);
                panel = { cvVisInset, getHeight() - cvVisInset - h, std::max (0, width - 2 * cvVisInset), h };
                body->setBounds (panel.reduced (cvVisPadX, cvVisPadY));
            }
        }

    protected:
        void addContext (juce::DynamicObject& o) const override
        {
            cardSetIfSet (o, "itemTag", tagText);
            cardSetIfSet (o, "itemBody", bodyValue);
            cardSetIfSet (o, "itemBodySubtext", bodySubtext);
            cardSetIfSet (o, "itemBgImageSrc", bgSrc);
            cardSetIfSet (o, "itemBgImageAlt", bgAlt);
        }

        juce::Rectangle<int> chipBox() const
        {
            return { getWidth() - cvVisInset - cvVisTopMin, cvVisInset, cvVisTopMin, cvVisTopMin };
        }

        juce::Rectangle<int> chevronBox() const override  { return chipBox().withSizeKeepingCentre (cvVisChevron, cvVisChevron); }

        void paintBackground (juce::Graphics& g, const theme::Tokens& t) override
        {
            const auto box = getLocalBounds().toFloat();
            juce::Path shape;
            shape.addRoundedRectangle (box, t.radiusLarge);
            g.setColour (t.panel);   // highlight-subtle, clickable or not
            g.fillPath (shape);

            const auto zoomed = box.withSizeKeepingCentre (box.getWidth() * coverScale(), box.getHeight() * coverScale());
            const auto cover = [&] (juce::Graphics& cg) { cvPaintCover (cg, t, picture, shape, box, zoomed, cvVisGradTop, cvVisGradBottom); };
            cover (g);

            if (picture.state() == ImPicture::State::shown)   // over a plain card the blur would read the same flat colour
            {
                const auto stamp = cvStamp (picture, t, coverScale(), cvVisGradTop, cvVisGradBottom);

                if (auto* tag = firstTag())
                    tagBlur.paint (g, tag->getBounds(), (float) tag->getHeight() * 0.5f, stamp, cover);

                if (chevronShown())
                    chipBlur.paint (g, chipBox(), t.radiusLarge, stamp, cover);
            }

            g.setColour (clickable() ? theme::secondaryInkOf (*this) : t.border);   // border-interactive whenever clickable
            g.drawRoundedRectangle (box.reduced (0.5f), t.radiusLarge, 1.0f);

            if (! panel.isEmpty())   // rendered only when there is a body
            {
                g.setColour (t.field);   // the reference's foreground, one step above the card
                g.fillRoundedRectangle (panel.toFloat(), t.radiusMedium);
                g.setColour (t.border);
                g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), t.radiusMedium, 1.0f);
            }

            if (chevronShown())
            {
                g.setColour (t.display.withAlpha (cvVisChipAlpha));
                g.fillRoundedRectangle (chipBox().toFloat(), t.radiusLarge);
            }
        }

        juce::Colour chevronColour() const override  { return theme::themeOf (*this).displayInk; }

    private:
        RenderedComponent* firstTag() const
        {
            const auto live = cvLive (tagMounted);
            return live.empty() ? nullptr : live.front();
        }

        RenderedComponent* firstBody() const
        {
            const auto live = cvLive (bodyMounted);
            return live.empty() ? nullptr : live.front();
        }

        int panelHeight (int width) const
        {
            auto* body = firstBody();
            return body == nullptr ? 0 : body->getPreferredHeight (std::max (0, width - 2 * cvVisInset - 2 * cvVisPadX)) + 2 * cvVisPadY;
        }

        ImPicture picture { nullptr, true, false };
        CvBackdropBlur tagBlur, chipBlur;
        std::vector<juce::Component::SafePointer<juce::Component>> tagMounted, bodyMounted;
        juce::var tagText, bodyValue, bodySubtext, bgSrc, bgAlt;
        juce::Rectangle<int> panel;
    };

    //==========================================================================
    void registerContextCompositeVisual (ComponentRegistry& registry)
    {
        auto add = [&registry] (const char* name, juce::StringArray slots, auto make, bool leaveSlotValues)
        {
            auto def = standardComponent (name, std::move (slots), make);
            def.slotValuesForUpdates = leaveSlotValues;   // an item reads its raw title, header and footer values for the click context
            registry.add (std::move (def));
        };

        add ("ContextCardItem", { "title" }, [] { return std::make_unique<ContextCardItem>(); }, true);
        add ("CompositeCardItem", { "header", "body", "footer" }, [] { return std::make_unique<CompositeCardItem>(); }, true);
        add ("VisualCardItem", { "body", "tag" }, [] { return std::make_unique<VisualCardItem>(); }, true);

        // maxPerRow, carousel widths (wide, narrow; 1 rem = 16 px), carousel allowed, the numbered action label.
        add ("ContextCardBlock", { "items" },
             [] { return std::make_unique<CardBlockLayout> (CardBlockConfig { 3, 280, 240, true, "Context card" }); }, false);
        add ("CompositeCardBlock", { "items" },
             [] { return std::make_unique<CardBlockLayout> (CardBlockConfig { 2, 320, 280, true, "Composite card" }); }, false);
        add ("VisualCardBlock", { "items" },
             [] { return std::make_unique<CardBlockLayout> (CardBlockConfig { 3, 320, 280, true, "Visual card" }); }, false);
    }
}
