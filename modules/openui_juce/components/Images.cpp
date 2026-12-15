#include "Standard.h"
#include "Shared.h"
#include "ButtonFace.h"

// Image, ImageBlock, ImageGallery, ImageText, ImageTextLarge (Milestone 4, task 10). Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 17-21 (OpenUI react-ui 0.20.3); design 6.4. The unity build lists
// TextComponents.cpp, Cards.cpp, Table.cpp and Modal.cpp first, so this file reuses TextBlock, TextRun, textProp, the sunk
// fill of the card family, TblPagerButton, MoCloseButton and buttonOutlineWash.
//
// Every picture comes from the Panel's ImageLoader (RenderContext::services): fetched and decoded off the message thread,
// delivered here only while the asking component is alive. A component asks again only when its URL changes, so a re-parse
// never refetches. Failure is silent (design 6.4): Image keeps its 3:2 box with the placeholder, ImageBlock is hidden
// (keeping its space, as the reference's visibility: hidden), ImageText keeps its square, the gallery its tile.
//
// ImageGallery opens a full-size preview in the Panel's OverlayHost, as Modal does: a card over a dimmed backdrop, never a
// desktop window; Escape, the backdrop or the X close it, the chevrons (or the arrow keys) step through the images.
// `details` is accepted and never shown, as in the reference; ImageTextLarge's `bold` is accepted and ignored (design 6.1).
// ponytail: no blurred backdrop on ImageBlock (the image at 20%, unblurred), no loading spinner, no thumbnail strip in the
// preview (the chevrons and "N of M" step through instead); add them if the look needs them.

namespace openui::render
{
    namespace
    {
        constexpr int imBlockHeight = 240, imBlockPadY = 16,
                      imBlockPadX = 20, imBlockBorder = 4, imGap = 8, imGalleryMax = 376, imMaxTiles = 5, imTextGap = 12,
                      imThumb = 40, imBanner = 180, imPreviewWidth = 720, imPreviewHeight = 640, imPad = 12, imPager = 28;
        constexpr float imBackdropAlpha = 0.2f;

        /** One picture: asks the Panel's loader when its URL changes, then draws the image or the placeholder. */
        class ImPicture final : public juce::Component
        {
        public:
            enum class State { none, loading, shown, failed };

            /** `cornerToken`: the theme radius the corner reads in paint, or nullptr for a square picture. */
            ImPicture (float theme::Tokens::* cornerToken, bool cover, bool outlined)  : corner (cornerToken), fill (cover), border (outlined)
            {
                setInterceptsMouseClicks (false, false);
            }

            /** Called when the state changes (loading -> shown or failed): the owner may need to hide or re-measure. */
            std::function<void()> onStateChanged;

            /** `settled`: the URL is as finally written (imSrcSettled). Until then nothing is asked for: each prefix of a
                streaming URL that has a host would be a real request. The placeholder shows meanwhile. */
            void show (const juce::String& url, const PanelServices* services, bool settled)
            {
                if (url == current)
                    return;

                if (! settled)
                {
                    current = {};   // asked for once settled, even when it ends where it is now
                    image = {};
                    setState (url.isEmpty() ? State::none : State::loading);
                    return;
                }

                current = url;
                image = {};
                auto* loader = services != nullptr ? services->images : nullptr;

                if (url.isEmpty() || loader == nullptr)
                {
                    setState (url.isEmpty() ? State::none : State::failed);
                    return;
                }

                setState (State::loading);
                loader->request (url, *this, [safe = juce::Component::SafePointer<ImPicture> (this), url] (const juce::Image& got)
                {
                    if (safe != nullptr && safe->current == url)   // a newer URL may have replaced this one meanwhile
                        safe->arrived (got);
                });
            }

            State state() const  { return now; }
            const juce::Image& picture() const  { return image; }

            void paint (juce::Graphics& g) override
            {
                const auto box = getLocalBounds().toFloat();
                juce::Path shape;
                shape.addRoundedRectangle (box, corner != nullptr ? theme::themeOf (*this).*corner : 0.0f);

                if (now == State::shown)
                {
                    juce::Graphics::ScopedSaveState keep (g);

                    if (g.reduceClipRegion (shape))
                        g.drawImage (image, box, fill ? juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination
                                                      : juce::RectanglePlacement::centred);
                }
                else
                {
                    g.setColour (theme::themeOf (*this).ground);   // the sunk fill
                    g.fillPath (shape);
                }

                if (border)
                {
                    g.setColour (theme::themeOf (*this).border);
                    g.strokePath (shape, juce::PathStrokeType (1.0f));
                }
            }

        private:
            void arrived (const juce::Image& got)
            {
                image = got;
                setState (got.isValid() ? State::shown : State::failed);
            }

            void setState (State s)
            {
                if (s == now)
                    return;

                now = s;
                repaint();

                if (onStateChanged)
                    onStateChanged();
            }

            float theme::Tokens::* corner;   // a member of the look's tokens, read in paint; nullptr: square
            bool fill, border;
            juce::String current;
            juce::Image image;
            State now = State::none;
        };

        /** Whether a prop is as finally written (review, task 10 fix round 1): not while the component's own statement is
            the unfinished tail of the stream, nor while the snapshot ends inside an open string or bracket, which may be a
            statement this src reads (the context says nothing about which statements a prop came from). The reconciler
            calls update() again when its statement closes and when the stream ends, so the final URL is asked for once. */
        bool imSrcSettled (const RenderContext& ctx)
        {
            return ! ctx.statementOpen && ! (ctx.streaming && ctx.runtime != nullptr && ctx.runtime->current().incomplete);
        }

        /** The accessibility role of a component that is a picture (its title, the alt, is set by the reconciler). */
        std::unique_ptr<juce::AccessibilityHandler> imImageHandler (juce::Component& c)
        {
            return std::make_unique<juce::AccessibilityHandler> (c, juce::AccessibilityRole::image);
        }

        //======================================================================
        /** Image(alt, src?): a full-width 3:2 box, the picture cropped to fill it, a 1 px border. */
        class ImImage final : public RenderedComponent, public ImageShown
        {
        public:
            ImImage()  { addAndMakeVisible (picture); }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                picture.show (textProp (p, "src"), ctx.services, imSrcSettled (ctx));
            }

            void resized() override                      { picture.setBounds (getLocalBounds()); }
            int getPreferredHeight (int width) override  { return juce::roundToInt ((float) width * 2.0f / 3.0f); }
            int getPreferredWidth (int maxWidth) override  { return maxWidth; }
            bool showsImage() const override             { return picture.state() == ImPicture::State::shown; }

            std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override  { return imImageHandler (*this); }

        private:
            ImPicture picture { &theme::Tokens::radiusMedium, true, true };
        };

        //======================================================================
        /** ImageBlock(src, alt?): a 240 px block, the picture framed in the middle over a faint copy of itself. Nothing
            without a src; hidden (its space kept) when the picture fails. */
        class ImImageBlock final : public RenderedComponent, public ImageShown
        {
        public:
            ImImageBlock()
            {
                picture.setVisible (false);   // only its loading and its image are used; this paints both
                addChildComponent (picture);
                picture.onStateChanged = [this]
                {
                    setVisible (! failed());
                    repaint();
                };
            }

            /** A parent mounting this makes it visible again: a failed block stays hidden. */
            void visibilityChanged() override
            {
                if (isVisible() && failed())
                    setVisible (false);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                const auto src = textProp (p, "src");
                const bool hadSrc = hasSrc;
                hasSrc = src.isNotEmpty();
                picture.show (src, ctx.services, imSrcSettled (ctx));

                if (hadSrc != hasSrc)
                    invalidatePreferredSize();
            }

            int getPreferredHeight (int) override          { return hasSrc ? imBlockHeight : 0; }
            int getPreferredWidth (int maxWidth) override  { return maxWidth; }
            bool showsImage() const override               { return isVisible() && picture.state() == ImPicture::State::shown; }

            void paint (juce::Graphics& g) override
            {
                if (! hasSrc)
                    return;

                const auto box = getLocalBounds().toFloat();
                juce::Path outer;
                outer.addRoundedRectangle (box, theme::themeOf (*this).radiusLarge);   // the block is a card
                g.setColour (theme::themeOf (*this).ground);   // the sunk fill
                g.fillPath (outer);

                if (picture.state() != ImPicture::State::shown)
                    return;

                const auto& image = picture.picture();

                {
                    juce::Graphics::ScopedSaveState keep (g);

                    if (g.reduceClipRegion (outer))
                    {
                        g.setOpacity (imBackdropAlpha);
                        g.drawImage (image, box, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
                    }
                }

                // The picture: as tall as the block's padded area, as wide as its proportions allow.
                const auto area = box.reduced ((float) imBlockPadX, (float) imBlockPadY);
                const auto aspect = (float) image.getWidth() / (float) std::max (1, image.getHeight());
                const auto w = std::min (area.getWidth(), area.getHeight() * aspect);
                const auto frame = juce::Rectangle<float> (w, area.getHeight()).withCentre (area.getCentre());
                juce::Path inner;
                inner.addRoundedRectangle (frame, theme::themeOf (*this).radiusMedium);   // the picture in it is a display

                {
                    juce::Graphics::ScopedSaveState keep (g);

                    if (g.reduceClipRegion (inner))
                        g.drawImage (image, frame, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
                }

                g.setColour (findColour (juce::ResizableWindow::backgroundColourId));
                g.strokePath (inner, juce::PathStrokeType ((float) imBlockBorder));
            }

            std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override  { return imImageHandler (*this); }

        private:
            bool failed() const  { return picture.state() == ImPicture::State::failed; }

            ImPicture picture { nullptr, true, false };
            bool hasSrc = false;
        };

        //======================================================================
        /** ImageText(src, alt?, title, subtitle?, bold?, layout?, imageSize?): a square thumbnail beside (or above) a title
            and a subtitle; the text as the card family's IconText. */
        class ImImageText final : public TextBlock, public ImageShown
        {
        public:
            ImImageText()  : TextBlock ({ textBodySmHeavy, textBodySm }, 0, 0)
            {
                addAndMakeVisible (picture);
                runs[0]->useMarkdown (markdown::MdProfile::inlineOnly);   // the title and subtitle are inline markdown (Task 2.4)
                runs[1]->useMarkdown (markdown::MdProfile::inlineOnly);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                vertical = textProp (p, "layout") == "vertical";
                const auto size = p.props["imageSize"];
                box = size.isInt() || size.isDouble() ? juce::jlimit (8, 512, (int) size) : imThumb;
                const TextStyle titleStyle { vertical ? 16.0f : 14.0f, (bool) p.props["bold"] || ! vertical, 1.5f };
                const TextStyle subtitleStyle { 14.0f, false, 1.5f };

                if (! runs[0]->hasStyle (titleStyle))     runs[0]->setStyle (titleStyle);
                if (! runs[1]->hasStyle (subtitleStyle))  runs[1]->setStyle (subtitleStyle);

                linkTargets (ctx);
                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "subtitle"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                runs[1]->label.setSecondary();
                picture.show (textProp (p, "src"), ctx.services, imSrcSettled (ctx));
                contentLeft = vertical ? 0 : box + imTextGap;
                changed();
            }

            void resized() override
            {
                // Beside the square the text is centred on it; under it, the text starts below it.
                contentTop = vertical ? box + imTextGap : std::max (0, (box - textHeight (getWidth())) / 2);
                TextBlock::resized();
                picture.setBounds (0, vertical ? 0 : std::max (0, (textHeight (getWidth()) - box) / 2), box, box);
            }

            int getPreferredHeight (int width) override
            {
                const auto text = textHeight (width);
                return vertical ? box + (text > 0 ? imTextGap + text : 0) : std::max (box, text);
            }

            int getPreferredWidth (int maxWidth) override
            {
                return vertical ? std::min (maxWidth, std::max (box, TextBlock::getPreferredWidth (maxWidth)))
                                : TextBlock::getPreferredWidth (maxWidth);
            }

            bool showsImage() const override  { return picture.state() == ImPicture::State::shown; }

        private:
            /** The runs' height alone, without the room kept above them. */
            int textHeight (int width)
            {
                const auto top = std::exchange (contentTop, 0);
                const auto h = TextBlock::getPreferredHeight (width);
                contentTop = top;
                return h;
            }

            ImPicture picture { &theme::Tokens::radiusMedium, true, false };
            int box = imThumb;
            bool vertical = false;
        };

        //======================================================================
        /** ImageTextLarge(src, alt?, title, subtitle?, bold?): a full-width 180 px banner over a bold title and a subtitle. */
        class ImImageTextLarge final : public TextBlock, public ImageShown
        {
        public:
            ImImageTextLarge()  : TextBlock ({ textBodyDefaultHeavy, textBodySm }, 0, 0)
            {
                addAndMakeVisible (picture);
                contentTop = imBanner + imTextGap;
                runs[0]->useMarkdown (markdown::MdProfile::inlineOnly);
                runs[1]->useMarkdown (markdown::MdProfile::inlineOnly);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                linkTargets (ctx);
                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "subtitle"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                runs[1]->label.setSecondary();
                picture.show (textProp (p, "src"), ctx.services, imSrcSettled (ctx));
                changed();
            }

            void resized() override
            {
                TextBlock::resized();
                picture.setBounds (0, 0, getWidth(), imBanner);
            }

            int getPreferredHeight (int width) override    { return std::max (imBanner, TextBlock::getPreferredHeight (width)); }
            int getPreferredWidth (int maxWidth) override  { return maxWidth; }
            bool showsImage() const override               { return picture.state() == ImPicture::State::shown; }

        private:
            ImPicture picture { &theme::Tokens::radiusMedium, true, false };
        };

        //======================================================================
        /** A grid tile: a button showing one picture. */
        class ImTile final : public juce::Button
        {
        public:
            ImTile()  : juce::Button ({})   // no button text: the reconciler would title the tile with it (titleInner)
            {
                addAndMakeVisible (picture);
                setMouseCursor (juce::MouseCursor::PointingHandCursor);
            }

            void resized() override  { picture.setBounds (getLocalBounds()); }

            void paintButton (juce::Graphics&, bool, bool) override {}

            void paintOverChildren (juce::Graphics& g) override
            {
                if (isOver())
                {
                    g.setColour (theme::themeOf (*this).ink.withAlpha (0.08f));   // darkens on a light ground, lightens on a dark one
                    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::themeOf (*this).radiusMedium);
                }

                if (hasKeyboardFocus (false))
                {
                    g.setColour (findColour (juce::Label::textColourId));
                    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), theme::themeOf (*this).radiusMedium, 1.5f);
                }
            }

            ImPicture picture { &theme::Tokens::radiusMedium, true, false };
        };

        /** The gallery's preview: the card the overlay shows. */
        class ImPreview final : public juce::Component
        {
        public:
            ImPreview()
            {
                heading.setText ("All Photos");
                setTitle ("All Photos");
                addAndMakeVisible (heading.label);
                addAndMakeVisible (close);
                addAndMakeVisible (picture);
                addAndMakeVisible (previous);
                addAndMakeVisible (next);
                addAndMakeVisible (counter.label);
                setWantsKeyboardFocus (true);
            }

            /** Centres the card in the overlay, within the reference's 720 x 640 and the Panel's 90% x 85%. */
            void place()
            {
                if (auto* parent = getParentComponent())
                {
                    const auto area = parent->getLocalBounds();
                    const auto w = std::min (imPreviewWidth, juce::roundToInt ((float) area.getWidth() * 0.9f));
                    const auto h = std::min (imPreviewHeight, juce::roundToInt ((float) area.getHeight() * 0.85f));
                    setBounds (juce::Rectangle<int> (w, h).withCentre (area.getCentre()));
                }
            }

            void parentHierarchyChanged() override  { place(); }
            void parentSizeChanged() override       { place(); }

            void resized() override
            {
                const auto w = getWidth();
                const auto headWidth = std::max (1, w - 3 * imPad - imPager);
                heading.label.setBounds (imPad, imPad + (imPager - heading.heightAt (headWidth)) / 2, headWidth, heading.heightAt (headWidth));
                close.setBounds (w - imPad - imPager, imPad, imPager, imPager);
                const auto footY = getHeight() - imPad - imPager;
                previous.setBounds (imPad, footY, imPager, imPager);
                next.setBounds (w - imPad - imPager, footY, imPager, imPager);
                const auto counterWidth = std::max (1, w - 4 * imPad - 2 * imPager);
                counter.label.setBounds (2 * imPad + imPager, footY + (imPager - counter.heightAt (counterWidth)) / 2, counterWidth,
                                         counter.heightAt (counterWidth));
                picture.setBounds (imPad, 2 * imPad + imPager, std::max (0, w - 2 * imPad), std::max (0, footY - 3 * imPad - imPager));
            }

            void paint (juce::Graphics& g) override
            {
                const auto box = getLocalBounds().toFloat();
                g.setColour (findColour (juce::ResizableWindow::backgroundColourId));
                g.fillRoundedRectangle (box, theme::themeOf (*this).radiusLarge);   // the preview is a card over the page
                g.setColour (buttonOutlineWash (findColour (juce::GroupComponent::outlineColourId), findColour (juce::Label::textColourId)));
                g.drawRoundedRectangle (box.reduced (0.5f), theme::themeOf (*this).radiusLarge, 1.0f);
            }

            bool keyPressed (const juce::KeyPress& key) override
            {
                auto& button = key == juce::KeyPress::leftKey ? static_cast<juce::Button&> (previous)
                             : key == juce::KeyPress::rightKey ? static_cast<juce::Button&> (next)
                                                               : static_cast<juce::Button&> (close);

                if (&button == &close || ! button.isEnabled())
                    return false;

                button.triggerClick();
                return true;
            }

            std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
            {
                return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
            }

            TextRun heading { textBodyDefaultHeavy };
            TextRun counter { textBodySm };
            MoCloseButton close;
            ImPicture picture { &theme::Tokens::radiusMedium, false, false };
            TblPagerButton previous { "Previous image", false }, next { "Next image", true };
        };

        //======================================================================
        /** ImageGallery(images): up to five tiles in the reference's grid, a Show All button past five, a preview on click. */
        class ImGallery final : public RenderedComponent, public ImageGalleryView
        {
        public:
            ImGallery()
            {
                showAll.setLook ({ ButtonVariant::primary, false, false, 1 });   // size small
                showAll.setButtonText ("Show All");
                showAll.onClick = [this] { openAt (0); };
                addChildComponent (showAll);
                preview.close.onClick = [this] { closePreview(); };
                preview.previous.onClick = [this] { step (-1); };
                preview.next.onClick = [this] { step (1); };
            }

            ~ImGallery() override
            {
                if (auto* overlay = overlayHost())   // null when the Panel went first
                    overlay->hide (preview);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                if (ctx.services != nullptr)
                    services = ctx.services;

                settled = imSrcSettled (ctx);

                std::vector<Entry> fresh;

                if (const auto* list = p.props["images"].getArray())
                    for (const auto& item : *list)
                        if (item.isObject())
                            fresh.push_back ({ item["src"].isString() ? item["src"].toString() : juce::String(),
                                               item["alt"].isString() ? item["alt"].toString() : juce::String() });

                entries = std::move (fresh);
                syncTiles();

                if (entries.empty())
                    closePreview();
                else if (previewOpen())
                    showIndex (std::min (index, (int) entries.size() - 1));
            }

            void resized() override
            {
                const auto rects = tileRects (getLocalBounds());

                for (size_t i = 0; i < tiles.size(); ++i)
                    tiles[i]->setBounds (rects[i]);

                // .openui-gallery__show-all-button: absolute, bottom 5px, right 5px; a small Button is buttonSizes[1] high and as wide as the Button makes it
                const auto& small = buttonSizes[1];
                const auto width = buttonPreferredWidth (1, showAll.getButtonText(), getWidth());
                showAll.setBounds (getWidth() - 5 - width, getHeight() - 5 - small.height, width, small.height);
            }

            int getPreferredHeight (int width) override
            {
                return entries.empty() ? 0 : std::min (imGalleryMax, juce::roundToInt ((float) width * 2.0f / 3.0f));
            }

            int getPreferredWidth (int maxWidth) override  { return maxWidth; }

            int tileCount() const override  { return (int) tiles.size(); }

            juce::Button* tile (int i) override
            {
                return juce::isPositiveAndBelow (i, (int) tiles.size()) ? tiles[(size_t) i].get() : nullptr;
            }

            juce::Button* showAllButton() override          { return &showAll; }
            juce::Component& previewContent() override      { return preview; }
            bool previewOpen() const override               { auto* o = overlayHost(); return o != nullptr && o->isShowing (preview); }
            int previewIndex() const override               { return index; }
            juce::Button& previewButton (bool forward) override  { return forward ? static_cast<juce::Button&> (preview.next)
                                                                                    : static_cast<juce::Button&> (preview.previous); }
            bool previewShowsImage() const override         { return preview.picture.state() == ImPicture::State::shown; }

        private:
            struct Entry
            {
                juce::String src, alt;
            };

            juce::String altOf (int i) const
            {
                const auto& alt = entries[(size_t) i].alt;
                return alt.isNotEmpty() ? alt : "Gallery image " + juce::String (i + 1);
            }

            /** As many tiles as images (at most five), each showing its image; tiles are made once and kept. */
            void syncTiles()
            {
                const auto wanted = (size_t) std::min ((int) entries.size(), imMaxTiles);
                const auto before = tiles.size();

                while (tiles.size() > wanted)
                    tiles.pop_back();

                while (tiles.size() < wanted)
                {
                    const auto i = (int) tiles.size();
                    auto& t = tiles.emplace_back (std::make_unique<ImTile>());
                    t->onClick = [this, i] { openAt (i); };
                    addAndMakeVisible (*t);
                }

                for (size_t i = 0; i < tiles.size(); ++i)
                {
                    tiles[i]->setTitle (altOf ((int) i));   // a button with a title of its own keeps it (titleInner)
                    tiles[i]->picture.show (entries[i].src, services, settled);
                }

                showAll.setVisible (entries.size() > (size_t) imMaxTiles);
                showAll.toFront (false);   // .openui-gallery__show-all-button is absolute, painted after the grid: above the tiles

                if (before != tiles.size() || (before == 0) != entries.empty())
                {
                    resized();
                    invalidatePreferredSize();
                }
            }

            /** The reference's grid areas for 1 to 5 images, 8 px apart. */
            std::vector<juce::Rectangle<int>> tileRects (juce::Rectangle<int> area) const
            {
                const auto n = (int) tiles.size();
                const auto halfW = (area.getWidth() - imGap) / 2, halfH = (area.getHeight() - imGap) / 2;
                const auto left = area.withWidth (halfW), right = area.withTrimmedLeft (halfW + imGap);

                switch (n)
                {
                    case 0:  return {};
                    case 1:  return { area };
                    case 2:  return { left, right };
                    case 3:  return { left, right.withHeight (halfH), right.withTrimmedTop (halfH + imGap) };
                    case 4:
                    {
                        const auto bottom = right.withTrimmedTop (halfH + imGap);
                        const auto quarter = (bottom.getWidth() - imGap) / 2;
                        return { left, right.withHeight (halfH), bottom.withWidth (quarter), bottom.withTrimmedLeft (quarter + imGap) };
                    }
                    default:
                    {
                        // columns 2fr 1fr 1fr, two rows, the first image across both rows
                        const auto unit = (area.getWidth() - 2 * imGap) / 4;
                        const auto first = area.withWidth (2 * unit);
                        const auto rest = area.withTrimmedLeft (2 * unit + imGap);
                        const auto colW = (rest.getWidth() - imGap) / 2;
                        const auto top = rest.withHeight (halfH), bottom = rest.withTrimmedTop (halfH + imGap);
                        return { first, top.withWidth (colW), top.withTrimmedLeft (colW + imGap),
                                 bottom.withWidth (colW), bottom.withTrimmedLeft (colW + imGap) };
                    }
                }
            }

            /** The Panel's overlay, read now: null outside a Panel or once the Panel has gone (R11 rule 5). */
            OverlayHost* overlayHost() const  { return services != nullptr ? services->overlay : nullptr; }

            void openAt (int i)
            {
                auto* overlay = overlayHost();

                if (overlay == nullptr || entries.empty())
                    return;   // not in a Panel: nowhere to show it

                showIndex (i);

                if (! overlay->isShowing (preview))
                    overlay->show (preview, juce::Component::getCurrentlyFocusedComponent(), [] {});
            }

            void closePreview()
            {
                if (auto* overlay = overlayHost())
                    overlay->hide (preview);
            }

            void step (int delta)
            {
                showIndex (juce::jlimit (0, (int) entries.size() - 1, index + delta));
            }

            void showIndex (int i)
            {
                index = std::max (0, i);
                const auto count = (int) entries.size();
                preview.picture.show (entries[(size_t) index].src, services, settled);
                preview.picture.setTitle (altOf (index));
                preview.counter.setText (juce::String (index + 1) + " of " + juce::String (count));
                preview.previous.setEnabled (index > 0);
                preview.next.setEnabled (index < count - 1);
                preview.resized();
            }

            std::vector<Entry> entries;
            std::vector<std::unique_ptr<ImTile>> tiles;
            ButtonFace showAll;   // the reference's `<Button variant="primary" size="small">` (ImageGallery.js line 41), the shared button face
            ImPreview preview;
            const PanelServices* services = nullptr;   // R11 rule 5: kept until this is destroyed; its members are read at each use
            int index = 0;
            bool settled = true;   // the last update's imSrcSettled; a gesture between updates uses it
        };
    }

    void registerImageComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Image", {}, [] { return std::make_unique<ImImage>(); }));
        registry.add (standardComponent ("ImageBlock", {}, [] { return std::make_unique<ImImageBlock>(); }));
        registry.add (standardComponent ("ImageGallery", {}, [] { return std::make_unique<ImGallery>(); }));
        registry.add (standardComponent ("ImageText", {}, [] { return std::make_unique<ImImageText>(); }));
        registry.add (standardComponent ("ImageTextLarge", {}, [] { return std::make_unique<ImImageTextLarge>(); }));
    }
}
