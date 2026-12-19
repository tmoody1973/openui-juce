#pragma once

#include "RackHost.h"
#include "ui/Look.h"

#include <functional>
#include <vector>

namespace sixteen
{
    /** The rack's twelve device slots: the pads, three synths and eight effects (the master is not one). */
    inline constexpr int totalSlots = 12;

    /** Decision 024: the signal path as the engine applied it, one row per chain, each ending in "Master": `{ "1 Pads", "Master" }`,
        `{ "2 Synth", "3 EQ", "4 Compressor", "Master" }`. A key is the device's position and name. A chain starts at every active
        source (the pads, each synth, a synth's pre-filter tap or the plugin's input when an effect takes it) and at an effect that
        hears nothing (the diagnostics say why); it follows `RackDevice::heard`, never the model's text. Rows go by their first
        device's position. */
    std::vector<std::vector<juce::String>> signalPathRows (const std::vector<RackDevice>& rack);

    /** Active devices other than the master, out of totalSlots. */
    int slotsInUse (const std::vector<RackDevice>& rack);

    /** The empty-slot row's sentence: "Ask for another device: 2 synths and 7 effects free." */
    juce::String freeSlotsText (const std::vector<RackDevice>& rack);
}

namespace sixteen::ui
{
    /** The Signal path card (docs/mockups/light/4-rack, right column): the rows as light keys joined by fixed arrows, the device
        that changed last in the accent, and the engine's routing diagnostics under the rows in its own words. App-drawn, never
        generated. Message thread only. */
    class SignalPathPanel final : public juce::Component
    {
    public:
        /** Reads the rack and the diagnostics again; repaints only when something moved. */
        void refresh (const std::vector<RackDevice>& rack, const juce::StringArray& diagnostics);

        const std::vector<std::vector<juce::String>>& rows() const  { return shown; }
        /** The key in the accent: the device that arrived, or whose source, type or bypass changed, last (empty until one does). A move
            alone that shifts the others does not take the accent; the lit device keeps it under its new number. */
        juce::String accented() const;
        juce::String diagnosticText() const  { return diagnostics.joinIntoString ("\n"); }

        int preferredHeight (int width) const;
        int rowsBottom() const       { return layout (getWidth()).rowsBottom; }
        int diagnosticTop() const    { return layout (getWidth()).diagnosticTop; }

        void paint (juce::Graphics&) override;

    private:
        struct Placed { juce::String text; juce::Rectangle<int> key, arrow; };
        struct Layout { std::vector<Placed> keys; int rowsBottom = 0, diagnosticTop = 0, height = 0; };
        Layout layout (int width) const;

        std::vector<std::vector<juce::String>> shown;
        juce::StringArray diagnostics;
        juce::String accentDevice;        // RackDevice::device of the lit key
        std::vector<RackDevice> last;
        bool seenOnce = false;
    };

    /** The dashed "SLOT n, EMPTY" row under the last device (4-rack): what is still free, from the rack. A click opens the eight
        effect types and "Something else…"; a pick pre-fills the request field through `onPrefill` and sends nothing. */
    class EmptySlot final : public juce::Component
    {
    public:
        static constexpr int height = 43;

        void setRack (const std::vector<RackDevice>& rack);

        juce::String label() const  { return slotLabel; }
        juce::String text() const   { return sentence; }

        /** Items 1 to 8 are the effect types in order, 9 "Something else…". */
        juce::PopupMenu menu() const;
        /** What a menu pick does: "Add a Reverb for " ("an" before EQ), or "Add a " for item 9. */
        void choose (int itemId);

        std::function<void (const juce::String&)> onPrefill;

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::String slotLabel, sentence;
    };
}
