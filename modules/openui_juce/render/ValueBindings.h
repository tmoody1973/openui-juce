#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>

// The renderer's one hook for a value that lives outside the program (an audio parameter, say). A host implements
// ValueBindings and gives it to the Panel (Panel::setValueBindings); a control whose `$variable` the host describes then
// takes its range and text from the host and reports a person's changes to it as gestures. The renderer knows nothing
// of audio: this file has no audio include.
//
// The name handed to `describe` and `connect` is exactly the one the control's binding holds, in one of two forms: a
// Slider or Select passes its `$variable` with the `$` the language store keeps ("$pad1_res"); a toggle item passes its
// bare item name ("pads_lofi"). The renderer neither strips nor adds a `$`; the host accepts both (openui_audio's
// ParameterBridge strips one leading `$` to find the parameter ID).

namespace openui::render
{
    struct BoundValue
    {
        enum class Kind { number, toggle, choice };

        Kind kind = Kind::number;
        juce::NormalisableRange<double> range;        // number: range, interval, skew
        juce::StringArray choices;                    // choice: exact texts, in order
        juce::var defaultValue;
        std::function<juce::String (double)> toText;  // number: the parameter's own text
        juce::String unit;                            // number: the parameter's unit label ("Hz", "%"), empty when it has none
    };

    /** One live link between a control and the host's value. Destroying it ends the link. */
    class BindingConnection
    {
    public:
        virtual ~BindingConnection() = default;
        virtual void begin() = 0;                           // drag start
        virtual void move (const juce::var& value) = 0;     // during a drag
        virtual void end() = 0;                             // drag end
        virtual void complete (const juce::var& value) = 0; // key, wheel, typed value, pick

        /** The host's value now, in store units (what `onChanged` would deliver). Read once, right after `connect`, by a
            control that has to show the host's value at load (a toggle item); `onChanged` only runs on later changes. */
        virtual juce::var current() const = 0;
    };

    class ValueBindings
    {
    public:
        virtual ~ValueBindings() = default;

        /** What `name` is, or nothing when the host does not own it (the control then behaves as unbound). */
        virtual std::optional<BoundValue> describe (const juce::String& name) const = 0;

        /** Links a control to `name`. `onChanged` runs on the message thread with the value's new value, in store units; the
            control shows it and writes nothing back. */
        virtual std::unique_ptr<BindingConnection> connect (const juce::String& name,
                                                            std::function<void (const juce::var&)> onChanged) = 0;
    };

    /** Told when the Panel's ValueBindings is replaced or removed (internal: FieldBase). */
    class BindingClient
    {
    public:
        virtual ~BindingClient() = default;
        virtual void bindingsChanged() = 0;
    };
}
