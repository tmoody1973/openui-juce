#pragma once

#include "FormTestHarness.h"

// Helpers shared by ChoiceTests.cpp and SliderTests.cpp (Task 10).

namespace openui::choicetest
{
    using namespace openui::formtest;

    inline std::vector<juce::Button*> chButtons (juce::Component* c)
    {
        std::vector<juce::Button*> out;

        if (c == nullptr)
            return out;

        for (auto* child : c->getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (child))
                out.push_back (b);

        return out;
    }

    inline void chClick (FmHarness& h, juce::Button* b)
    {
        if (b != nullptr)
            b->triggerClick();

        fmPump();
        h.panel.flushForTesting();
    }

    inline juce::var chValue (FmHarness& h, const juce::String& form, const juce::String& field)
    {
        return fmField (h.formState (form), form, field)["value"];
    }

    /** The drop-downs a person can see. */
    inline std::vector<juce::ComboBox*> chCombos (juce::Component* c)
    {
        std::vector<juce::ComboBox*> out;

        if (c != nullptr)
            for (auto* child : c->getChildren())
                if (auto* b = dynamic_cast<juce::ComboBox*> (child))
                    if (b->isVisible())
                        out.push_back (b);

        return out;
    }

    inline juce::Label* chLabel (juce::Component* c, const juce::String& id)
    {
        if (c != nullptr)
            for (auto* child : c->getChildren())
                if (child->getComponentID() == id)
                    return dynamic_cast<juce::Label*> (child);

        return nullptr;
    }

    /** Commits text into an editable Label as its editor does on return (Label::setText with a notification runs onTextChange). */
    inline void chTypeInto (FmHarness& h, juce::Label* label, const juce::String& text)
    {
        if (label == nullptr)
            return;

        label->setText (text, juce::sendNotificationSync);
        fmPump();
        h.panel.flushForTesting();
    }

    inline juce::String chOptions (juce::ComboBox* c)
    {
        juce::StringArray out;

        if (c != nullptr)
            for (int i = 0; i < c->getNumItems(); ++i)
                out.add (c->getItemText (i));

        return out.joinIntoString (",");
    }

    /** JSON text with every number printed as a double, so 10 and 10.0 compare equal. */
    inline juce::String chJson (const juce::var& v)
    {
        if (auto* a = v.getArray())
        {
            juce::StringArray parts;

            for (const auto& e : *a)
                parts.add (chJson (e));

            return "[" + parts.joinIntoString (",") + "]";
        }

        if (v.isInt() || v.isInt64() || v.isDouble())
            return juce::String ((double) v);

        return juce::JSON::toString (v, true);
    }

}
