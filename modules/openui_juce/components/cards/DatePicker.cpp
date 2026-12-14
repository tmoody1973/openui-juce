#include "Calendar.h"
#include "../FieldBase.h"
#include "../../theme/Theme.h"

// DatePicker (Milestone 5, task 3.3): a form field whose text opens a Calendar in the overlay host's popover layer.
//
// Value shapes (m5-rulings-cards.md Rulings 1 and 2): single is an ISO "YYYY-MM-DD" string; range is an object { from, to } of two such strings.
// Range clicks (Ruling 4): the first click writes { from }; a second click writes { from, to } (earlier first, so an end before the start swaps);
// a click on a complete range starts a new one. The popover stays open after a pick (the reference does not close it).
// Anchor click (Ruling 5): a click on the field while its popover is open closes it and does not reopen it. The host's scrim covers the anchor,
// so the click reaches the scrim, which dismisses.

namespace openui::render::cards
{
    namespace
    {
        constexpr int dpFieldHeight = 36, dpTextPad = 12, dpChevronWidth = 28;

        struct DpSelection
        {
            std::optional<Ymd> from, to;
        };

        /** What a stored value selects. The `to` of a range counts only when `from` is valid (Ruling 2). */
        DpSelection dpSelectionOf (const juce::var& value, bool range)
        {
            DpSelection s;

            if (! range)
            {
                if (value.isString())
                    s.from = parseIsoDate (value.toString());

                return s;
            }

            if (value.getDynamicObject() == nullptr || value.isArray())
                return s;

            if (const auto& f = value["from"]; f.isString())
                s.from = parseIsoDate (f.toString());

            if (const auto& t = value["to"]; s.from && t.isString())
                s.to = parseIsoDate (t.toString());

            return s;
        }

        juce::var dpRangeValue (std::optional<Ymd> from, std::optional<Ymd> to)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("from", formatIsoDate (*from));

            if (to)
                object->setProperty ("to", formatIsoDate (*to));

            return juce::var (object);
        }

        Ymd dpToday()
        {
            const auto now = juce::Time::getCurrentTime();
            return moveDay ({ now.getYear(), now.getMonth() + 1, now.getDayOfMonth() }, 0);
        }

        int dpKey (Ymd d)  { return d.y * 10000 + d.m * 100 + d.d; }
    }

    //==========================================================================
    class DatePickerComponent final : public FieldBase, public DatePickerView, private juce::FocusChangeListener
    {
    public:
        DatePickerComponent() : FieldBase ("datepicker")
        {
            setWantsKeyboardFocus (true);
        }

        ~DatePickerComponent() override
        {
            stopListening();

            if (auto* host = overlayHost(); host != nullptr && calendarPtr != nullptr && host->popoverContent() == calendarPtr.getComponent())
                host->hidePopover();
        }

        void update (const ComponentProps& p, const RenderContext& ctx) override
        {
            services = ctx.services;
            FieldBase::update (p, ctx);

            // FieldBase reads no store without a runtime: the written literal is all there is. A pick stands until the
            // program's own literal changes (R10), so re-apply only on news.
            if (ctx.runtime == nullptr && (! seenLiteral || p.props["value"] != lastLiteral))
            {
                seenLiteral = true;
                lastLiteral = p.props["value"];
                applyIncoming (lastLiteral);
            }
        }

        int getPreferredHeight (int) override          { return dpFieldHeight; }
        int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

        //======================================================================
        void openCalendar() override
        {
            auto* host = overlayHost();

            if (isCalendarOpen() || host == nullptr)
                return;   // no overlay host: the field still shows its value, there is just no popover

            const auto selection = dpSelectionOf (synced, range);
            auto cal = std::make_unique<Calendar> (range);
            cal->setSelection (selection.from, selection.to);
            cal->setFocusDay (selection.from ? *selection.from : dpToday());
            cal->onPick = [safe = juce::Component::SafePointer<DatePickerComponent> (this)] (Ymd day)
            {
                if (safe != nullptr)
                    safe->picked (day);
            };

            calendarPtr = cal.get();
            host->showPopover (std::move (cal), *this,
                               [safe = juce::Component::SafePointer<DatePickerComponent> (this)]
                               {
                                   if (safe != nullptr)
                                       safe->closed (true);   // Escape or a click outside: the focus goes back to the field
                               });

            juce::Desktop::getInstance().addFocusChangeListener (this);
            listening = true;
            repaint();
        }

        void closeCalendar() override
        {
            if (! isCalendarOpen())
                return;

            if (auto* host = overlayHost(); host != nullptr && host->popoverContent() == calendarPtr.getComponent())
                host->hidePopover();

            closed (false);
        }

        bool isCalendarOpen() const override      { return calendarPtr != nullptr; }
        Calendar* calendar() const override       { return calendarPtr.getComponent(); }
        juce::String shownText() const override   { return fieldText (synced, range); }

        //======================================================================
        void paint (juce::Graphics& g) override
        {
            const auto& t = theme::themeOf (*this);
            const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
            const auto open = isCalendarOpen();

            g.setColour (t.field);
            g.fillRoundedRectangle (bounds, t.radiusMedium);

            if (fieldError().isNotEmpty())
            {
                g.setColour (t.danger.accent);
                g.drawRoundedRectangle (bounds, t.radiusMedium, 1.5f);
            }
            else if (open || hasKeyboardFocus (false))
            {
                g.setColour (t.focus);
                g.drawRoundedRectangle (bounds, t.radiusMedium, t.focusWidth);
            }
            else
            {
                g.setColour (t.border);
                g.drawRoundedRectangle (bounds, t.radiusMedium, 1.0f);
            }

            const auto set = dpSelectionOf (synced, range).from.has_value();
            g.setColour (set ? t.ink : theme::hintInkOf (*this));
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawText (shownText(), getLocalBounds().withTrimmedLeft (dpTextPad).withTrimmedRight (dpChevronWidth), juce::Justification::centredLeft, true);

            // A chevron that points up while the calendar is open: the open state does not rely on colour.
            const auto c = juce::Point<float> ((float) getWidth() - (float) dpChevronWidth * 0.5f, (float) getHeight() * 0.5f);
            const auto dy = open ? 2.5f : -2.5f;
            juce::Path chevron;
            chevron.startNewSubPath (c.x - 4.0f, c.y + dy);
            chevron.lineTo (c.x, c.y - dy);
            chevron.lineTo (c.x + 4.0f, c.y + dy);
            g.setColour (theme::secondaryInkOf (*this));
            g.strokePath (chevron, juce::PathStrokeType (1.5f));
        }

        void mouseDown (const juce::MouseEvent&) override
        {
            if (isCalendarOpen())
                closeCalendar();
            else
                openCalendar();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            const auto code = key.getKeyCode();

            if (code == juce::KeyPress::returnKey || code == juce::KeyPress::spaceKey || code == juce::KeyPress::downKey)
            {
                openCalendar();
                return true;
            }

            return false;
        }

        void focusGained (FocusChangeType) override  { repaint(); }
        void focusLost (FocusChangeType) override    { repaint(); }

    protected:
        void applyProps (const juce::var& props) override
        {
            const auto newRange = props["mode"].toString() == "range";

            if (newRange == range)
                return;

            closeCalendar();   // a calendar built for the other mode would pick the wrong shape
            range = newRange;
            repaint();
        }

        /** The calendar's focus and the month it shows are the person's: only the painted selection follows the store. */
        void applyIncoming (const juce::var& incoming) override
        {
            synced = incoming;

            if (calendarPtr != nullptr)
            {
                const auto selection = dpSelectionOf (synced, range);
                calendarPtr->setSelection (selection.from, selection.to);
            }

            repaint();
        }

        juce::var shownValue() const override  { return synced; }

        /** An unset field fails `required`; a range with only its start counts as chosen (Ruling 2 shows it as one date). */
        juce::var validationValue() const override
        {
            return dpSelectionOf (synced, range).from ? synced : juce::var();
        }

    private:
        OverlayHost* overlayHost() const  { return services != nullptr ? services->overlay : nullptr; }   // read at each use (R11 rule 5)

        void picked (Ymd day)
        {
            const auto current = dpSelectionOf (synced, range);
            std::optional<Ymd> from, to;
            juce::var next;

            if (! range)
            {
                from = day;
                next = formatIsoDate (day);
            }
            else
            {
                if (current.from && ! current.to)
                {
                    from = dpKey (day) >= dpKey (*current.from) ? *current.from : day;
                    to = dpKey (day) >= dpKey (*current.from) ? day : *current.from;
                }
                else
                {
                    from = day;   // nothing chosen yet, or a complete range: start again
                }

                next = dpRangeValue (from, to);
            }

            synced = next;
            validateNow();
            write (next);

            if (calendarPtr != nullptr)
                calendarPtr->setSelection (from, to);

            repaint();
        }

        void closed (bool returnFocus)
        {
            stopListening();
            calendarPtr = nullptr;
            repaint();

            if (returnFocus && isShowing())
                grabKeyboardFocus();
        }

        void stopListening()
        {
            if (listening)
                juce::Desktop::getInstance().removeFocusChangeListener (this);

            listening = false;
        }

        /** Focus moving anywhere outside the field and its calendar closes the popover (the reference closes on focus loss). */
        void globalFocusChanged (juce::Component* focused) override
        {
            if (focused == nullptr || calendarPtr == nullptr)
                return;

            if (focused == this || isParentOf (focused) || focused == calendarPtr.getComponent() || calendarPtr->isParentOf (focused)
                || calendarPtr->isMenuOpen())
                return;

            afterPass (*this, [this]
            {
                if (calendarPtr != nullptr && ! calendarPtr->isMenuOpen())
                    closeCalendar();
            });
        }

        PanelServices* services = nullptr;
        juce::Component::SafePointer<Calendar> calendarPtr;
        juce::var synced, lastLiteral;
        bool range = false, listening = false, seenLiteral = false;
    };
}
