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

        /** Controller ruling on S9. Called each time a Device that holds its slot (and is not removed) is updated with the reply
            ended, just after `setActive` on the first time, with its `settings`. The host applies the keys that are spoken edits
            (`position`, `input`, `bypass`) when the device first mounts and once after each new reply that wrote its statement,
            so a re-parse, a reopen or a reply that leaves the Device alone never undoes a person's click. Returns the keys it could not use;
            the Device reports them as it does the starting settings'. */
        std::function<juce::StringArray (juce::String kind, int slot, const juce::var& settings)> applySettingChanges;

        /** The header's Up and Down keys: move the device to `position` (1 up); the devices between shift one place. */
        std::function<void (juce::String kind, int slot, int position)> move;

        /** The header's Remove key: take the device off the rack (a 20 ms fade). From then `removed` is true until its statement
            leaves the program, and the Device shows collapsed. */
        std::function<void (juce::String kind, int slot)> remove;

        /** What effect slot 1-8 hears in the routing the engine applied (decision 024; never the model's word). `name` is the
            engine's name for the source ("Pads", "Synth 2", "Synth 1 pre-filter", "Fx 3", "Input") and `kind` / `slot` the device
            behind it, when there is one; `silence` is the engine's diagnostic when the effect gets silence. All empty when the
            effect is not in the routing. */
        struct Source { juce::String kind; int slot = 0; bool preFilter = false; juce::String name, silence; };
        std::function<Source (int slot)> source;

        /** The header's Change key (decision 024): puts `text` ("Change the Bass synth: ") in the request field and focuses it. Never sends. */
        std::function<void (juce::String text)> prefill;
    };

    /** `Device(kind, slot, children, type?, name?, settings?)` (R11): one device of Sixteen's rack. While it is on the panel its slot is
        active, and it draws the device header (position, name, kind, a Bypass switch bound to `{device}_bypass`, and Change, Up,
        Down and Remove keys; Change only pre-fills the request field) over its children; an effect's header has a line under it naming what the effect hears ("Follows Bass synth"). It acts only once its own statement is
        complete and the reply has ended, so a half-written `Device("syn` switches nothing; a slot another Device already holds,
        or a slot out of range, is a diagnostic and does nothing; removing the statement switches the slot off. */
    void registerDevice (render::ComponentRegistry&, DeviceServices&);

    class Device final : public render::RenderedComponent, private render::BindingClient, private juce::Timer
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
        /** An effect's line under the header: "Follows " and its source, or the engine's silence diagnostic; empty otherwise. */
        juce::String followsText() const  { return follows; }
        /** True while the host says its header's remove key took it off the rack: only the header shows. */
        bool isCollapsed() const  { return collapsed; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        void setSlotChildren (const juce::String&, const std::vector<juce::Component*>&) override;
        int getPreferredHeight (int width) override;
        int getPreferredWidth (int maxWidth) override;
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        struct Key { juce::String kind; int slot = 0; bool operator== (const Key&) const = default; };

        void timerCallback() override;
        void bindingsChanged() override  { relink(); }
        std::optional<Key> key() const;
        juce::String deviceId() const;
        juce::String sourceText() const;
        void relink();
        void layoutHeader();
        int topHeight() const;
        void reconsider();
        void release();
        void queueReport();
        void reportNew();

        DeviceServices& services;
        juce::ToggleButton bypassButton { "Bypass" };
        juce::TextButton changeButton { "Change" }, upButton { "Up" }, downButton { "Down" }, removeButton { "Remove" };
        render::PanelServices* panelServices = nullptr;
        std::unique_ptr<render::BindingConnection> bypassLink;
        juce::String linkedName, follows;
        bool collapsed = false;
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
