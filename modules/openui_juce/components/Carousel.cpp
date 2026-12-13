#include "Standard.h"
#include "Shared.h"
#include <numeric>

// Carousel (Milestone 4, task 8). Reference behaviour: docs/plans/research/m4-reference-behaviour.md section 15
// (OpenUI react-ui 0.20.3). Reuses TblPagerButton (Table.cpp, listed earlier in the unity build).
//
// The schema is `children: Content[][]` and a bare item is not a valid slide, so a program writes
// `Carousel([[t1, img1], [t2, img2]])`: each inner array is ONE slide, i.e. one page, its components stacked 12 px apart
// (the reference's slide column gap). The reconciler flattens the nested lists into one list of children, so the Carousel
// asks for the slot value too (ComponentDef::seesSlotValues, as TabItem does), reads how many components each slide has and
// cuts the flat list back into slides; when the counts do not add up (a second reference to a named statement is refused)
// it falls back to one page per child.
// A horizontal juce::Viewport holds a strip; every slide sits on the strip, one page each, as wide as the viewport.
// Previous and next buttons stand in a column on either side and page by exactly one item (itemsToScroll = 1). No
// scrollbar, no wheel or drag scrolling (Viewport::setScrollBarsShown, setScrollOnDragMode): the buttons are the only way,
// so the position is the instance's own index into the current children and the viewport simply follows it.
// R10: the children stay parented where the reconciler put them (on the strip); every page but the current one is hidden,
// never re-parented, so typed text on another page is the same live editor throughout.
// A child added while streaming never moves the position; if the children shrink below it, it clamps to the last page.
// ponytail: no smooth scroll animation, no 40 px edge fades, no slide padding, border or `variant` background.

namespace openui::render
{
    namespace
    {
        constexpr int crButtonGap = 4, crSlideGap = 12;

        /** One page: its components, stacked. They stay children of this slide while it is a slide of the same shape. */
        class CrSlide final : public juce::Component
        {
        public:
            void setItems (const std::vector<juce::Component*>& list)
            {
                for (auto& old : items)
                    if (old != nullptr && std::find (list.begin(), list.end(), old.getComponent()) == list.end())
                        removeChildComponent (old.getComponent());

                items.clear();

                for (auto* c : list)
                {
                    if (c->getParentComponent() != this)
                        addAndMakeVisible (c);

                    items.emplace_back (c);
                }
            }

            int heightAt (int width) const
            {
                int total = 0;

                for (auto& c : items)
                    if (auto* r = dynamic_cast<RenderedComponent*> (c.getComponent()))
                        total += (total > 0 ? crSlideGap : 0) + r->getPreferredHeight (width);
                    else if (c != nullptr)
                        total += (total > 0 ? crSlideGap : 0) + c->getHeight();

                return total;
            }

            void resized() override  { layout(); }

            /** Stacks the items at the current width. Called by resized() and by the Carousel's settle(): a slide whose size did
                not change (another slide is the tallest) gets no resized(), yet gained or regrew a child. */
            void layout()
            {
                int y = 0;

                for (auto& c : items)
                {
                    if (c == nullptr)
                        continue;

                    const auto h = dynamic_cast<RenderedComponent*> (c.getComponent())
                                       ? dynamic_cast<RenderedComponent*> (c.getComponent())->getPreferredHeight (getWidth())
                                       : c->getHeight();
                    c->setBounds (0, y, getWidth(), h);
                    y += h + crSlideGap;
                }
            }

            std::vector<juce::Component::SafePointer<juce::Component>> items;
        };

        class CrCarousel final : public RenderedComponent, public CarouselView
        {
        public:
            CrCarousel()
            {
                viewport.setScrollBarsShown (false, false);
                viewport.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::never);
                viewport.setViewedComponent (&strip, false);
                addAndMakeVisible (viewport);
                addChildComponent (prev);
                addChildComponent (next);
                prev.onClick = [this] { showPrevious(); };
                next.onClick = [this] { showNext(); };
            }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                slideSizes.clear();

                if (const auto* written = p.props["children"].getArray())
                    for (const auto& slide : *written)
                    {
                        int n = 0;

                        if (const auto* inner = slide.getArray())
                            for (const auto& item : *inner)
                                n += lang::asComponent (item) != nullptr ? 1 : 0;

                        if (n > 0)
                            slideSizes.push_back (n);
                    }
            }

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                std::vector<juce::Component*> live;

                for (auto* child : children)
                    if (child != nullptr)
                        live.push_back (child);

                std::vector<std::vector<juce::Component*>> groups;
                const auto total = std::accumulate (slideSizes.begin(), slideSizes.end(), 0);

                if (total == (int) live.size())
                {
                    size_t at = 0;

                    for (auto n : slideSizes)
                    {
                        groups.emplace_back (live.begin() + (std::ptrdiff_t) at, live.begin() + (std::ptrdiff_t) at + n);
                        at += (size_t) n;
                    }
                }
                else
                {
                    for (auto* c : live)
                        groups.push_back ({ c });
                }

                while (slides.size() > groups.size())
                {
                    slides.back()->setItems ({});
                    strip.removeChildComponent (slides.back().get());
                    slides.pop_back();
                }

                while (slides.size() < groups.size())
                {
                    slides.push_back (std::make_unique<CrSlide>());
                    strip.addChildComponent (*slides.back());
                }

                // A component moving to a slide with a higher index is removed from the old one before the new one adds it, so it is
                // briefly parentless inside this loop; nothing runs between the two calls, and every child ends up on a slide.
                for (size_t i = 0; i < groups.size(); ++i)
                    slides[i]->setItems (groups[i]);

                settle();
                invalidatePreferredSize();
            }

            //==================================================================
            int currentIndex() const override  { return index; }
            int pageCount() const override  { return (int) slides.size(); }
            void showNext() override  { go (index + 1); }
            void showPrevious() override  { go (index - 1); }
            juce::Button* pagerButton (bool nextButton) override  { return nextButton ? static_cast<juce::Button*> (&next) : &prev; }
            int viewPositionX() const override  { return viewport.getViewPositionX(); }
            int pageWidth() const override  { return viewport.getWidth(); }

            //==================================================================
            void resized() override  { settle(); }

            int getPreferredHeight (int width) override  { return pagesHeight (pageWidthFor (width)); }
            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        private:
            int pageWidthFor (int width) const
            {
                return std::max (0, width - 2 * (tblPagerButton + crButtonGap));
            }

            int pagesHeight (int pageW) const
            {
                int tallest = 0;

                for (auto& slide : slides)
                    tallest = std::max (tallest, slide->heightAt (pageW));

                return tallest;
            }

            // An all-unresolved slide (every component still streaming in) is dropped by update(), so later pages shift down
            // until it resolves; the index is kept, so the view can land on a neighbour for a moment.
            void go (int target)
            {
                const auto clamped = juce::jlimit (0, std::max (0, (int) slides.size() - 1), target);

                if (clamped != index)
                {
                    index = clamped;
                    settle();
                }
            }

            /** After the children, the size or the position changed: clamp, lay out, show the current page only. */
            void settle()
            {
                index = juce::jlimit (0, std::max (0, (int) slides.size() - 1), index);
                const auto pageW = pageWidthFor (getWidth());
                const auto pageH = pagesHeight (pageW);

                for (size_t i = 0; i < slides.size(); ++i)
                {
                    slides[i]->setBounds ((int) i * pageW, 0, pageW, pageH);
                    slides[i]->setVisible ((int) i == index);
                    slides[i]->layout();
                }

                const bool paged = slides.size() > 1;
                prev.setVisible (paged);
                next.setVisible (paged);
                prev.setEnabled (index > 0);
                next.setEnabled (index + 1 < (int) slides.size());

                strip.setSize (std::max (pageW, (int) slides.size() * pageW), pageH);
                viewport.setBounds (tblPagerButton + crButtonGap, 0, pageW, pageH);
                viewport.setViewPosition (index * pageW, 0);
                const auto middle = std::max (0, (pageH - tblPagerButton) / 2);
                prev.setBounds (0, middle, tblPagerButton, tblPagerButton);
                next.setBounds (getWidth() - tblPagerButton, middle, tblPagerButton, tblPagerButton);
            }

            std::vector<int> slideSizes;   // components per slide, from update(), used by setSlotChildren()
            juce::Component strip;   // before the viewport: the viewport is destroyed first
            std::vector<std::unique_ptr<CrSlide>> slides;   // the pages; each a child of the strip
            juce::Viewport viewport;
            TblPagerButton prev { "Previous slide", false }, next { "Next slide", true };
            int index = 0;
        };
    }

    void registerCarouselComponent (ComponentRegistry& registry)
    {
        auto carousel = standardComponent ("Carousel", { "children" }, [] { return std::make_unique<CrCarousel>(); });
        carousel.seesSlotValues = true;   // it cuts the flat children back into slides (see the top)
        registry.add (std::move (carousel));
    }
}
