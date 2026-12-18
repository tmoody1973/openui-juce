#pragma once

#include "FormTestHarness.h"

// Shared by EditableTableTests.cpp and EditableTableInteractionTests.cpp (Milestone 4 task 6).

namespace openui::ettest
{
    using namespace openui::formtest;

    inline render::EditableTableView* etView (render::RenderedComponent* c)  { return dynamic_cast<render::EditableTableView*> (c); }

    inline constexpr const char* etRoster =
        "root = Stack([tbl])\n"
        "tbl = EditableTable(\"roster\", [colName, colRole, colStart], [row1, row2])\n"
        "colName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
        "colRole = { type: \"select\", key: \"role\", header: \"Role\", options: [roleEng, roleDesign] }\n"
        "roleEng = { value: \"eng\", label: \"Engineering\" }\n"
        "roleDesign = { value: \"design\", label: \"Design\" }\n"
        "colStart = { type: \"date-single\", key: \"start\", header: \"Start Date\" }\n"
        "row1 = { id: \"1\", values: [\"Alex Kim\", \"eng\", \"2024-01-15\"] }\n"
        "row2 = { id: \"2\", values: [\"Jamie Lee\", \"design\", \"2024-03-02\"] }\n";

    inline constexpr const char* etNumbers =
        "root = Stack([tbl])\n"
        "tbl = EditableTable(\"nums\", [cName, cAge, cSite], [r1])\n"
        "cName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
        "cAge = { type: \"number\", key: \"age\", header: \"Age\" }\n"
        "cSite = { type: \"url\", key: \"site\", header: \"Site\" }\n"
        "r1 = { id: \"1\", values: [\"A\", 30, \"https://example.com\"] }\n";

    /** The roster's stored rows after a Save (void until then). */
    inline juce::var etStored (FmHarness& h)  { return fmField (h.formState ("roster"), "roster", "roster")["value"]; }

    /** Clicks a cell twice (select, then edit) and puts `text` in the editor; leaves the editor open. */
    inline juce::TextEditor* etBeginEdit (render::EditableTableView& v, int row, int column, const juce::String& text)
    {
        v.clickCell (row, column);
        v.clickCell (row, column);
        auto* editor = v.cellEditor();

        if (editor != nullptr)
            editor->setText (text, false);

        return editor;
    }

    inline bool etKey (juce::TextEditor& editor, int code, int modifiers = 0)
    {
        return editor.keyPressed (juce::KeyPress (code, juce::ModifierKeys (modifiers), 0));
    }

    inline int etCount (const std::vector<lang::HostEvent>& events, const juce::String& message)
    {
        int n = 0;

        for (const auto& e : events)
            n += e.humanFriendlyMessage == message ? 1 : 0;

        return n;
    }

    inline juce::TableListBox* etBox (juce::Component& c)
    {
        if (auto* t = dynamic_cast<juce::TableListBox*> (&c))
            return t;

        for (auto* child : c.getChildren())
            if (auto* t = etBox (*child))
                return t;

        return nullptr;
    }

    /** A click on the row component JUCE made, `dx` pixels into the cell: the same mouse down and up the OS would deliver
        (a synthetic click through the window's peer does not reach a component when the real pointer is elsewhere). */
    inline void etClick (juce::TableListBox& box, int row, int column, int dx, bool pump = true)
    {
        auto* rowComp = box.getComponentForRowNumber (row);

        if (rowComp == nullptr)
            return;

        const juce::Point<float> p ((float) (box.getHeader().getColumnPosition (column).getX() + dx), (float) rowComp->getHeight() / 2.0f);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier,
                                  juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                  juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY,
                                  rowComp, rowComp, now, p, now, 1, false);
        rowComp->mouseDown (e);
        rowComp->mouseUp (e);

        if (pump)
            fmPump();
    }

    /** What a key does when `c` has the keyboard focus and the menu is not the modal target: each parent in turn. */
    inline void etEscapeFrom (juce::Component& c)
    {
        for (auto* target = &c; target != nullptr; target = target->getParentComponent())
            if (target->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)))
                return;
    }

    /** Waits on a condition, not a fixed delay (up to two seconds). */
    template <typename Condition>
    inline void etWaitFor (Condition&& done)
    {
        for (int i = 0; i < 100 && ! done(); ++i)
        {
            juce::Thread::sleep (20);
            fmPump();
        }
    }

    /** `rows` rows of one text, one select and one URL column; every URL is invalid. */
    inline juce::String etTall (int rows)
    {
        juce::String s = "root = Stack([tbl])\ntbl = EditableTable(\"tall\", [cName, cRole, cSite], [";

        for (int i = 0; i < rows; ++i)
            s << (i > 0 ? ", " : "") << "r" << i;

        s << "])\ncName = { type: \"text\", key: \"name\", header: \"Name\" }\n"
             "cRole = { type: \"select\", key: \"role\", header: \"Role\", options: [oA, oB] }\n"
             "oA = { value: \"a\", label: \"Alpha\" }\noB = { value: \"b\", label: \"Beta\" }\n"
             "cSite = { type: \"url\", key: \"site\", header: \"Site\" }\n";

        for (int i = 0; i < rows; ++i)
            s << "r" << i << " = { id: \"" << i << "\", values: [\"n" << i << "\", \"a\", \"bad " << i << "\"] }\n";

        return s;
    }
}
