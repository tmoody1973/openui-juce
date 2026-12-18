#pragma once

#include <openui_juce/openui_juce.h>

#include <functional>

namespace openui::audio
{
    /** What a Device needs from the host. Must outlive every Device. All members are optional (a null one does nothing).
        Called on the message thread only; `kind` is "pads", "synth" or "effect"; `slot` counts from 1. */
    struct DeviceServices
    {
        /** Switches the slot on or off. Switching an inactive slot on also places it after the last active device. */
        std::function<void (juce::String kind, int slot, bool on)> setActive;

        /** Sets effect slot 1-8's type by name ("EQ", "Delay", ...). False when the host has no such type. */
        std::function<bool (int slot, juce::String type)> setEffectType;

        /** The device's place in the chain, 1 up; 0 when unknown. Shown in the header. */
        std::function<int (juce::String kind, int slot)> position;

        /** True for a device its header's remove button took off the rack: it stays off even though its statement is still
            in the program. */
        std::function<bool (juce::String kind, int slot)> removed;

        /** Decision 023. Called once for each Device that is about to switch its slot on (just before `setActive`), with the Device's
            `settings` object (parameter-name suffix -> starting value; only called when the program gave one). The host applies the
            values only if this is the device's first placement (never before activated, not already active); it always checks the
            keys. Returns the keys it did not take (unknown suffix, a value of the wrong kind, an unknown choice): the Device reports
            them as one diagnostic and drops them. */
        std::function<juce::StringArray (juce::String kind, int slot, const juce::var& settings)> applyStartingSettings;
    };

    /** `Device(kind, slot, children, type?, name?, settings?)` (R11): one device of Sixteen's rack. While it is on the panel its slot is
        active, and it draws the device header (position, name, kind) over its children. It acts only once its own statement is
        complete and the reply has ended, so a half-written `Device("syn` switches nothing; a slot another Device already holds,
        or a slot out of range, is a diagnostic and does nothing; removing the statement switches the slot off. */
    void registerDevice (render::ComponentRegistry&, DeviceServices&);

    class Device final : public render::RenderedComponent, private juce::Timer
    {
    public:
        explicit Device (DeviceServices&);
        ~Device() override;

        juce::String kindName() const  { return kind; }
        int slotNumber() const  { return slot; }
        /** True while this Device is the one that switched its slot on. */
        bool isOn() const  { return owning; }
        /** The header's name: the `name` argument, else "Pads", "Synth 2", or the effect's type. */
        juce::String displayName() const;
        int shownPosition() const  { return position; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        void setSlotChildren (const juce::String&, const std::vector<juce::Component*>&) override;
        int getPreferredHeight (int width) override;
        int getPreferredWidth (int maxWidth) override;
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        struct Key { juce::String kind; int slot = 0; bool operator== (const Key&) const = default; };

        void timerCallback() override;
        std::optional<Key> key() const;
        void reconsider();
        void release();
        void queueReport();
        void reportNew();

        DeviceServices& services;
        juce::String kind, typeName, nameProp, appliedType, problem;
        juce::var settings;   // the program's starting values (decision 023); read when the slot is first switched on
        int slot = 0, position = 0;
        bool ready = false, owning = false, reportedOnce = false;
        std::optional<Key> held;                        // what this Device switched on
        lang::Runtime* runtime = nullptr;
        juce::StringArray reported;
        std::vector<juce::Component::SafePointer<juce::Component>> body;

        friend struct DeviceRegistry;
    };
}
