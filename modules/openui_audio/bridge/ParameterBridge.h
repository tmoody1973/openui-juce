#pragma once

#include <map>
#include <memory>

namespace openui::audio
{
    /** Binds a processor's parameters to a Panel's `$variables`, both ways (design 5.3).

        Every juce::RangedAudioParameter whose ID is a legal variable name is bound: `$cutoff` is the parameter "cutoff".
        Bound names are host-owned (a declared default never reaches them) and the store holds each one in real units:
        a float parameter's value, an int parameter's integer, a bool parameter's bool, a choice parameter's exact text.

        - Control to sound: a bound control's connection wraps one juce::ParameterAttachment and turns the control's
          begin / move / end / complete into a host gesture.
        - Action to sound: `@Set` on a bound name becomes one complete gesture; `@Reset` moves the parameter to its own
          default as one complete gesture. A value of the wrong kind (text for a number, an unknown choice) is ignored
          and reported with Runtime::reportHostDiagnostic; the store goes back to the parameter's value.
        - Host to control: a parameter change (automation, a preset, another control) is stored with setHostState, on
          the message thread, before any control is told, and is never sent back to the parameter.
        - Read-only names (addReadOnly) are not parameters: `publish` stores them; a program's write to one has no effect
          on the audio and stands until the next publish.

        Names: describe and connect accept a name with or without one leading `$` (a Slider or Select passes "$cutoff",
        a toggle item its bare item name "mute").

        Lifetime: make the bridge after the Panel and the processor, and destroy it before either. The constructor sets
        the bridge as the Panel's ValueBindings; the destructor removes it first (which drops every control's
        connection), then clears the Runtime's onStateWrite and host-owned names. Message thread only. */
    class ParameterBridge final : public render::ValueBindings
    {
    public:
        ParameterBridge (juce::AudioProcessor&, render::Panel&);
        ~ParameterBridge() override;

        /** Stores `value` under the read-only `name` (with or without `$`), only when the store holds something else, so
            an unchanged value posts and redraws nothing. `name` must have been passed to addReadOnly. */
        void publish (const juce::String& name, const juce::var& value);

        /** Names (with or without `$`) the host publishes and the program only reads. Host-owned, as bound names are. */
        void addReadOnly (const juce::StringArray& names);

        /** The bound names, as the store keys them ("$cutoff"), in sorted order. */
        juce::StringArray boundNames() const;

        std::optional<render::BoundValue> describe (const juce::String& name) const override;
        std::unique_ptr<render::BindingConnection> connect (const juce::String& name,
                                                            std::function<void (const juce::var&)> onChanged) override;

    private:
        struct Bound;
        class Connection;

        Bound* find (const juce::String& name) const;
        void stateWritten (const juce::String& name, const juce::var& value, lang::WriteSource);
        void ownNames();

        render::Panel& panel;
        std::map<juce::String, std::unique_ptr<Bound>> bound;   // by store key ("$cutoff")
        juce::StringArray readOnly;                             // store keys

        JUCE_DECLARE_NON_COPYABLE (ParameterBridge)
    };
}
