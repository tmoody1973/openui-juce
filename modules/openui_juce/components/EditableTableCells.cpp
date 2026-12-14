#include "FieldBase.h"
#include "Shared.h"
#include "IconSet.h"
#include "cards/Calendar.h"

// EditableTable's cells (Milestone 4, task 6, fix round 1): the data types, how a cell is read, shown, parsed and painted, and the
// small widgets the table is made of (the editor, the header look with its icons, the URL warning mark). The table itself, with
// its keys, state and Save, is EditableTable.cpp (included after this file). Reference: m4-reference-behaviour.md section 11.

namespace openui::render
{
    namespace
    {
        struct EtOption
        {
            juce::String value, label;
        };

        struct EtColumn
        {
            juce::String type { "text" }, header;
            int width = 120;
            std::vector<EtOption> options;
        };

        struct EtRow
        {
            juce::String id;
            std::vector<juce::var> base, cur;
        };

        constexpr int etBarHeight = 40, etBarGap = 12, etDefaultWidth = 120, etMinWidth = 48, etScrollStep = 120;
        constexpr int etMarkSize = 14;

        const char* const etUrlWarning = "This might not be a valid URL";

        juce::String etText (const juce::var& v)  { return lang::toJsString (v); }

        /** Gives `c` the keyboard focus only when JUCE allows it: grabKeyboardFocus asserts on a component that is not showing
            (a table in a test with no window, or one not yet on screen). The one place focus is taken. */
        void etFocus (juce::Component& c)
        {
            if (c.isShowing() || c.isOnDesktop())
                c.grabKeyboardFocus();
        }

        /** The reference's `isValidUrl` is not in the report. m4-rulings.md Ruling 17 named JUCE's `URL::isWellFormed()`, but
            that is a stub that only checks the text is not empty (juce_URL.cpp L346-350, "xxx TODO"), so it is not called:
            the rule here is a scheme of letters, digits, "+", "." or "-", something after "://", and no whitespace. */
        bool etIsValidUrl (const juce::String& text)
        {
            const auto t = text.trim();
            const auto scheme = t.indexOf ("://");
            return scheme > 0
                   && t.substring (0, scheme).containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+.-")
                   && t.length() > scheme + 3 && ! t.containsAnyOf (" \t\r\n");
        }

        /** A link a click may open: valid, and http or https (never `javascript:`, `file:` and the like). */
        bool etIsWebUrl (const juce::String& text)
        {
            const auto t = text.trim();
            return etIsValidUrl (t) && (t.startsWithIgnoreCase ("http://") || t.startsWithIgnoreCase ("https://"));
        }

        /** The value a typed text gives a cell of `type`: `parseFloat` (NaN is 0) for a number, the trimmed text otherwise. */
        juce::var etParse (const juce::String& type, const juce::String& text)
        {
            if (type == "number")
            {
                const auto d = text.trim().getDoubleValue();   // 0 for what parseFloat reads as NaN
                return std::isfinite (d) ? (d == std::floor (d) && std::abs (d) < 1.0e9 ? juce::var ((int) d) : juce::var (d)) : juce::var (0);
            }

            return type == "text" ? juce::var (text) : juce::var (text.trim());
        }

        /** The header icon of a column type (the reference's Link / CalendarDays / List / Type; all four are in the bundled set). */
        juce::String etIconName (const juce::String& type)
        {
            return type == "url" ? "link" : type == "date-single" ? "calendar-days" : type == "select" ? "list" : "type";
        }

        int etTotalWidth (const std::vector<EtColumn>& columns)
        {
            int total = 0;

            for (const auto& c : columns)
                total += c.width;

            return total;
        }

        std::vector<EtColumn> etParseColumns (const juce::var& list)
        {
            std::vector<EtColumn> out;

            if (const auto* items = list.getArray())
            {
                for (const auto& item : *items)
                {
                    EtColumn c;
                    const auto type = etText (item["type"]);
                    c.type = type == "number" || type == "date-single" || type == "select" || type == "url" ? type : "text";
                    c.header = etText (item["header"]);
                    const auto w = item["width"];
                    c.width = w.isInt() || w.isInt64() || w.isDouble() ? std::max (etMinWidth, (int) w) : etDefaultWidth;

                    if (const auto* options = item["options"].getArray())
                        for (const auto& o : *options)
                            c.options.push_back ({ etText (o["value"]), etText (o["label"]) });

                    out.push_back (std::move (c));
                }
            }

            return out;
        }

        bool etChanged (const EtRow& row, int column)
        {
            const auto at = [column] (const std::vector<juce::var>& v) { return (size_t) column < v.size() ? etText (v[(size_t) column]) : juce::String(); };
            return at (row.cur) != at (row.base);
        }

        /** The incoming rows over the current ones: a cell the person changed keeps their value, any other follows the data. */
        std::vector<EtRow> etMergeRows (const std::vector<EtRow>& rows, const juce::var& incoming)
        {
            std::vector<EtRow> next;

            if (const auto* items = incoming.getArray())
            {
                for (const auto& item : *items)
                {
                    EtRow r;
                    r.id = etText (item["id"]);

                    if (const auto* values = item["values"].getArray())
                        r.base.assign (values->begin(), values->end());

                    r.cur = r.base;
                    const auto old = std::find_if (rows.begin(), rows.end(), [&] (const EtRow& o) { return o.id == r.id; });

                    if (old != rows.end())
                    {
                        r.cur.resize (std::max (r.cur.size(), old->cur.size()));   // a cell the data has no value for can still be edited

                        for (size_t i = 0; i < old->cur.size(); ++i)
                            if (etChanged (*old, (int) i))
                                r.cur[i] = old->cur[i];   // an edit survives
                    }

                    next.push_back (std::move (r));
                }
            }

            return next;
        }

        juce::var etCellVar (const EtRow& row, int column)
        {
            return column >= 0 && (size_t) column < row.cur.size() ? row.cur[(size_t) column] : juce::var();
        }

        /** What a cell shows: its text, or a Select cell's option label ("" for a value no option has). */
        juce::String etShownText (const EtRow& row, const EtColumn& column, int columnIndex)
        {
            const auto text = etText (etCellVar (row, columnIndex));

            if (column.type != "select")
                return text;

            for (const auto& o : column.options)
                if (o.value == text)
                    return o.label;

            return {};
        }


        /** The width the text of a cell takes (a link is clickable over it only). */
        float etTextWidth (const juce::String& text)
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (textFontFor (textBodySm), text, 0.0f, 0.0f);
            return glyphs.getBoundingBox (0, -1, true).getWidth();
        }

        /** The cell: a tint when changed, the text (or the Select placeholder), a link underline for a link. The URL warning
            mark is a component of its own (EtMark), so it can carry a tooltip. */
        void etPaintCell (juce::Graphics& g, const EtRow& row, const EtColumn& column, int columnIndex, juce::Colour ink,
                          juce::Colour secondaryInk, juce::Colour tint, int width, int height, bool warning, bool selected, juce::Colour outline)
        {
            if (etChanged (row, columnIndex))
            {
                g.setColour (tint.withAlpha (0.18f));
                g.fillRect (0, 0, width, height - 1);
            }

            const auto text = etShownText (row, column, columnIndex);
            const auto placeholder = text.isEmpty() && column.type == "select";
            const auto room = std::max (0, width - 2 * tblCellPad - (warning ? etMarkSize + 8 : 0));
            g.setFont (textFontFor (textBodySm));
            g.setColour (placeholder ? secondaryInk : ink);
            g.drawText (placeholder ? juce::String ("Select an option") : text, tblCellPad, 0, room, height - 1, juce::Justification::centredLeft, true);

            if (column.type == "url" && etIsWebUrl (text))
            {
                const auto w = std::min ((float) room, etTextWidth (text));
                g.fillRect ((float) tblCellPad, (float) height * 0.5f + 8.0f, w, 1.0f);   // it looks like a link, and is one
            }

            if (selected)
            {
                g.setColour (outline);
                g.drawRect (0, 0, width, height - 1, 2);
            }
        }

        //======================================================================
        /** A TextEditor that offers a key to the table first (Enter, Tab and Escape end an edit there). */
        struct EtEditor final : juce::TextEditor
        {
            bool keyPressed (const juce::KeyPress& key) override  { return (onKey && onKey (key)) || juce::TextEditor::keyPressed (key); }

            std::function<bool (const juce::KeyPress&)> onKey;
        };

        /** The warning mark of a URL cell that is not a valid URL: a real component so it can show a tooltip (the Panel's
            TooltipWindow is a child of the Panel, never a desktop window). A click on it is a click on its cell. */
        class EtMark final : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            EtMark()  { setTooltip (etUrlWarning); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

            void paint (juce::Graphics& g) override
            {
                const auto r = getLocalBounds().toFloat();
                juce::Path triangle;
                triangle.addTriangle (r.getCentreX(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom());
                const auto& t = theme::themeOf (*this);
                g.setColour (t.warning.accent);
                g.fillPath (triangle);
                g.setColour (t.panel);   // the "!" is cut out of the triangle in the ground's colour
                g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
                g.drawText ("!", getLocalBounds().translated (0, 2), juce::Justification::centred, false);
            }

            void mouseUp (const juce::MouseEvent& e) override  { if (onClick && contains (e.getPosition())) onClick(); }

            std::function<void()> onClick;
        };

        /** Calls `tick` on a timer: the watch on a Select cell's pop-up, which JUCE closes without telling the ComboBox. */
        struct EtTicker final : juce::Timer
        {
            void timerCallback() override  { if (tick) tick(); }
            std::function<void()> tick;
        };

        /** Every mouse-down anywhere in the app, for its lifetime (Desktop::addGlobalMouseListener; removed in the destructor,
            so no call outlives the table that owns it). A click on space that takes no focus moves no focus, so this is how
            the table hears "clicking outside the table deselects". */
        struct EtOutsideClicks final : juce::MouseListener
        {
            EtOutsideClicks()            { juce::Desktop::getInstance().addGlobalMouseListener (this); }
            ~EtOutsideClicks() override  { stop(); }

            /** Leaves the Desktop's global listeners; a second call does nothing (ListenerList::remove of a listener not there). */
            void stop()  { juce::Desktop::getInstance().removeGlobalMouseListener (this); onDown = nullptr; }

            void mouseDown (const juce::MouseEvent& e) override  { if (onDown) onDown (e.eventComponent); }
            std::function<void (juce::Component*)> onDown;
        };
        //======================================================================
        /** What the header row is built from: a change in it rebuilds the columns. */
        juce::String etSignature (const std::vector<EtColumn>& columns)
        {
            juce::String signature;

            for (const auto& c : columns)
                signature << c.type << "|" << c.header << "|" << c.width << ";";

            return signature;
        }

        /** The widths as written; a table narrower than its container shares the spare room out. */
        void etLayoutColumns (juce::TableHeaderComponent& header, const std::vector<EtColumn>& columns, int inner, bool scrolls)
        {
            const auto n = (int) columns.size();
            const auto spare = scrolls ? 0 : (inner - etTotalWidth (columns)) / std::max (1, n);
            int used = 0;

            for (int i = 0; i < n; ++i)
            {
                const auto w = i + 1 == n && ! scrolls ? std::max (etMinWidth, inner - used) : columns[(size_t) i].width + spare;
                header.setColumnWidth (i + 1, w);
                used += w;
            }
        }

        /** The calendar of a `date-single` cell: the DatePicker's Calendar (cards/Calendar.h) in the overlay host's popover layer, anchored on the
            cell's editor. A pick hands back the ISO date; Escape or a click outside calls `dismissed`. A member of the table: the callbacks check the
            table is alive, and the table closes this in its destructor (the host is read from `services` at each use, R11 rule 5). */
        struct EtDatePopover
        {
            bool isOpen() const  { return content != nullptr; }

            void open (PanelServices* services, juce::Component& owner, juce::Component& anchor, const juce::String& current,
                       std::function<void (const juce::String&)> pick, std::function<void()> dismissed)
            {
                auto* host = services != nullptr ? services->overlay : nullptr;

                if (host == nullptr || isOpen())
                    return;   // no overlay host: the cell stays a text cell

                const auto day = cards::parseIsoDate (current);
                const juce::Component::SafePointer<juce::Component> safe (&owner);
                content = cards::openCalendarPopover (*host, anchor, false, day, std::nullopt,
                                                      [safe, onChosen = std::move (pick)] (cards::Ymd d)  { if (safe != nullptr) onChosen (cards::formatIsoDate (d)); },
                                                      [this, safe, onDismissed = std::move (dismissed)]
                                                      {
                                                          if (safe == nullptr)
                                                              return;

                                                          content = nullptr;
                                                          onDismissed();
                                                      },
                                                      [this] (cards::Calendar& c)  { content = &c; });   // open before the host moves the focus: the table's focus handling reads isOpen()
            }

            /** Closes it without a `dismissed` call. */
            void close (PanelServices* services)
            {
                if (auto* host = services != nullptr ? services->overlay : nullptr;
                    host != nullptr && content != nullptr && host->popoverContent() == content.getComponent())
                    host->hidePopover();

                content = nullptr;
            }

            juce::Component::SafePointer<juce::Component> content;
        };
    }
}
