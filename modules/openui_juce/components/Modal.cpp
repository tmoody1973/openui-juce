#include "Standard.h"
#include "Shared.h"

// Modal (Milestone 4, task 9). Reference behaviour: docs/plans/research/m4-reference-behaviour.md section 16 (OpenUI
// react-ui 0.20.3); design 6.3, 6.3a and 6.3b. The unity build lists TextComponents.cpp, Layout.cpp, Buttons.cpp and
// Disclosure.cpp first, so this file reuses TextRun, LayoutStackComponent, buttonOutlineWash and dcPlace.
//
// IN THE FLOW a Modal is nothing (preferred height 0). It owns a CARD: a title, a close button and its children. The
// reconciler mounts the `children` slot into the card's body as for any container and knows nothing of overlays. Closed,
// the card is attached to nothing, so its children keep their state (typed text, the same live editor) across close and
// reopen. Open, the Modal asks the Panel's OverlayHost (RenderContext::services) to show the card over a dimmed backdrop;
// closing or destroying the Modal takes it back out. The card is a child of the overlay, itself a child of the Panel: never
// a desktop window, and it draws in the Panel's look.
//
// OPEN STATE. `open` bound to `$var`: the store decides; @Set($var, true) opens it, and Escape, the close button or a
// backdrop click write `$var = false` (the reference's field.setValue(false)). The card closes at once and the write is
// posted: another Modal opening replaces this one from inside a reconcile pass, where no write may happen (R11 rule 1);
// until it lands, the store's `true` does not reopen the card. While the Modal's own statement is the
// unfinished tail of the stream (R11 rule 2) a close hides the card at once but the write is held: it is made when the
// statement closes, after that pass, and until then the store's `true` does not reopen it. `open` a literal (or absent):
// the state is the instance's own (design 6.1, a deliberate difference: the reference writes a field literally named
// "open"); the literal is its initial value, and a new literal from a later parse is a new initial value. `true` or
// "true" opens, as the reference's `value === true || "true"`.
//
// Sizes (the reference's Modal.scss): sm 400, md 560 (default), lg 720 px wide, at most 90% of the Panel's width and 85% of
// its height; corner radius 12; header padding 12 with the title (body heavy) and a 28 px close button holding an 18 px X;
// body padding 12, 12 px between children, scrolling when taller than the card.
// ponytail: no 0.15 s fade-in, no body scroll lock (the overlay covers the Panel, which is the whole page here).

namespace openui::render
{
    namespace
    {
        constexpr int moPad = 12, moGap = 12, moClose = 28, moTitleGap = 8;
        constexpr float moMaxWidth = 0.9f, moMaxHeight = 0.85f;

        int moWidthFor (const juce::String& size)
        {
            return size == "sm" ? 400 : size == "lg" ? 720 : 560;
        }

        bool moIsTrue (const juce::var& v)
        {
            return v.isBool() ? (bool) v : v.isString() && v.toString() == "true";
        }

        /** The card's body: its children stacked 12 px apart. Not reconciled itself: the Modal hands it the slot. */
        class MoBody final : public LayoutStackComponent
        {
        public:
            MoBody()  { spec.gap = moGap; }
            void update (const ComponentProps&, const RenderContext&) override {}
        };

        /** The card the overlay shows: centred in its parent, sized by its content within the limits above. */
        class MoCard final : public juce::Component
        {
        public:
            MoCard()
            {
                addAndMakeVisible (heading.label);
                addAndMakeVisible (close);
                scroller.setViewedComponent (&body, false);
                scroller.setScrollBarsShown (true, false);
                scroller.setWantsKeyboardFocus (false);   // the card takes the focus, then Tab goes to the children
                addAndMakeVisible (scroller);
                body.onPreferredSizeChanged = [this] { place(); };   // a child grew or arrived: re-measure the card
                setWantsKeyboardFocus (true);   // the reference focuses the content on open
            }

            void setHeading (const juce::String& text)
            {
                if (text == heading.label.getText() && text == getTitle())
                    return;

                heading.setText (text);
                setTitle (text);   // the dialog's accessible name
                place();
            }

            void setWidthLimit (int width)
            {
                if (width != widthLimit)
                {
                    widthLimit = width;
                    place();
                }
            }

            /** Centres the card in its parent at the size its content asks for. Nothing while it has no parent (closed). */
            void place()
            {
                auto* parent = getParentComponent();

                if (parent == nullptr)
                    return;

                const auto area = parent->getLocalBounds();
                const auto w = std::max (0, std::min (widthLimit, juce::roundToInt ((float) area.getWidth() * moMaxWidth)));
                const auto wanted = headerHeight (w) + moPad + body.getPreferredHeight (std::max (0, w - 2 * moPad)) + moPad;
                const auto h = std::min (wanted, juce::roundToInt ((float) area.getHeight() * moMaxHeight));
                setBounds (juce::Rectangle<int> (w, h).withCentre (area.getCentre()));
                layout();   // setBounds lays out only when the size changed; a child may have changed at the same size
            }

            void parentHierarchyChanged() override  { place(); }
            void parentSizeChanged() override       { place(); }
            void resized() override                 { layout(); }

            void paint (juce::Graphics& g) override
            {
                const auto box = getLocalBounds().toFloat();
                g.setColour (findColour (juce::ResizableWindow::backgroundColourId));   // the Panel's ground: its text colours suit it
                g.fillRoundedRectangle (box, theme::themeOf (*this).radiusLarge);   // a card's corner
                g.setColour (buttonOutlineWash (findColour (juce::GroupComponent::outlineColourId), findColour (juce::Label::textColourId)));
                g.drawRoundedRectangle (box.reduced (0.5f), theme::themeOf (*this).radiusLarge, 1.0f);
            }

            std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
            {
                return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
            }

            TextRun heading { textBodyDefaultHeavy };
            MoCloseButton close;
            MoBody body;

        private:
            int titleWidth (int w) const  { return std::max (1, w - 2 * moPad - moClose - moTitleGap); }

            int headerHeight (int w)
            {
                return moPad + std::max (moClose, heading.heightAt (titleWidth (w))) + moPad;
            }

            void layout()
            {
                const auto w = getWidth();
                const auto head = headerHeight (w);
                const auto row = head - 2 * moPad;
                dcPlace (heading, moPad, moPad + (row - heading.heightAt (titleWidth (w))) / 2, titleWidth (w));
                close.setBounds (w - moPad - moClose, moPad + (row - moClose) / 2, moClose, moClose);
                scroller.setBounds (moPad, head + moPad, std::max (0, w - 2 * moPad), std::max (0, getHeight() - head - 2 * moPad));

                auto bodyWidth = scroller.getWidth();
                auto bodyHeight = body.getPreferredHeight (bodyWidth);

                if (bodyHeight > scroller.getHeight())   // scrolls: make room for the bar
                {
                    bodyWidth = std::max (0, bodyWidth - scroller.getScrollBarThickness());
                    bodyHeight = body.getPreferredHeight (bodyWidth);
                }

                body.setSize (bodyWidth, bodyHeight);
            }

            juce::Viewport scroller;
            int widthLimit = moWidthFor ({});
        };

        //======================================================================
        class MoModal final : public RenderedComponent, public ModalView
        {
        public:
            MoModal()
            {
                card.close.onClick = [this] { closedByPerson(); };
            }

            ~MoModal() override
            {
                if (overlay != nullptr)   // null when the Panel went first (its overlay is destroyed before this)
                    overlay->hide (card);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                const auto& title = p.props["title"];
                card.setHeading (title.isString() ? title.toString() : juce::String());
                card.setWidthLimit (moWidthFor (p.props["size"].toString()));
                runtime = ctx.runtime;
                statementOpen = ctx.statementOpen;

                if (ctx.services != nullptr)
                    overlay = ctx.services->overlay;

                const auto binding = p.bindings.find ("open");
                boundVar = binding != p.bindings.end() ? binding->second : juce::String();
                bool wanted = false;

                if (boundVar.isNotEmpty())
                {
                    // R11 rule 2: a close made while the statement was open is written once it has closed, outside this pass.
                    if (closeHeld && ! statementOpen)
                        queueClosedWrite();

                    wanted = ! closeHeld && moIsTrue (p.props["open"]);
                }
                else
                {
                    closeHeld = false;
                    const auto& literal = p.props["open"];

                    if (! literal.equalsWithSameType (lastLiteral))
                    {
                        lastLiteral = literal;
                        localOpen = moIsTrue (literal);
                    }

                    wanted = localOpen;
                }

                setOpen (wanted);
            }

            void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
            {
                card.body.setSlotChildren (slot, children);   // the body asks the card to re-measure (onPreferredSizeChanged)
            }

            void resized() override {}   // its children live in the card, not here
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }

            juce::Component& modalContent() override  { return card; }
            juce::Button& closeButton() override      { return card.close; }

        private:
            void setOpen (bool wanted)
            {
                if (overlay == nullptr)
                    return;   // not in a Panel: nowhere to show it

                const auto shown = overlay->isShowing (card);

                if (wanted && ! shown)
                    overlay->show (card, juce::Component::getCurrentlyFocusedComponent(),
                                   [safe = juce::Component::SafePointer<MoModal> (this)]
                                   {
                                       if (safe != nullptr)
                                           safe->dismissed();
                                   });
                else if (! wanted && shown)
                    overlay->hide (card);
            }

            void closedByPerson()
            {
                if (overlay != nullptr)
                    overlay->hide (card);

                dismissed();
            }

            /** The card has been taken off screen by a person (Escape, the X, the backdrop) or by another overlay. */
            void dismissed()
            {
                if (boundVar.isEmpty())
                {
                    localOpen = false;
                    return;
                }

                // Closed now; `$var = false` is always posted, never written here: a second Modal's show replaces this
                // one from inside a reconcile pass (R11 rule 1), and until the write lands a re-parse must not reopen it.
                closeHeld = true;

                if (! statementOpen)   // R11 rule 2: no binding is final yet; update() queues it when the statement closes
                    queueClosedWrite();
            }

            void queueClosedWrite()
            {
                if (std::exchange (writeQueued, true))
                    return;

                afterPass (*this, [this] { releaseHeldClose(); });
            }

            void releaseHeldClose()
            {
                closeHeld = false;
                writeQueued = false;
                writeClosed();
            }

            void writeClosed()
            {
                if (runtime == nullptr || boundVar.isEmpty())
                    return;

                auto* rt = runtime;   // copies first: the write may lead the host to delete the Panel, and this with it
                const auto var = boundVar;
                rt->setState (var, false);
            }

            MoCard card;
            juce::Component::SafePointer<OverlayHost> overlay;
            lang::Runtime* runtime = nullptr;
            juce::String boundVar;
            juce::var lastLiteral;
            bool localOpen = false, statementOpen = false, closeHeld = false, writeQueued = false;
        };
    }

    void registerModalComponent (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Modal", { "children" }, [] { return std::make_unique<MoModal>(); }));
    }
}
