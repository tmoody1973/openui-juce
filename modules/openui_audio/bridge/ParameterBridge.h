#pragma once

#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace openui::audio
{
    /** Binds a processor's parameters to a Panel's `$variables`, both ways (design 5.3).

        Every juce::RangedAudioParameter whose ID is a legal variable name is bound: `$cutoff` is the parameter "cutoff".
        Bound names are host-owned (a declared default never reaches them) and the store holds each one in real units:
        a float parameter's value, an int parameter's integer, a bool parameter's bool, a choice parameter's exact text.

        - Control to sound: a bound control's connection turns the control's begin / move / end / complete into a host
          gesture. Drags on one parameter share one gesture, however many controls take part.
        - Action to sound: `@Set` on a bound name becomes one complete gesture; `@Reset` moves the parameter to its own
          default as one complete gesture. A control that is not binding-aware (a RadioGroup, a Select over a number)
          writes only the store; that write moves the parameter the same way. While a drag on the parameter is open, any
          of these joins the drag's gesture instead of opening a second one. A value of the wrong kind (text for a
          number, an unknown choice, a number that is not finite) is ignored and reported with
          Runtime::reportHostDiagnostic; the store goes back to the parameter's value.
        - Host to control: a parameter change the bridge did not make (automation, a preset, the host's own editor) is
          stored on the message thread, all changed parameters in one Runtime::setHostStates (one evaluation), and is
          never sent back to the parameter. Off the message thread (a host's audio thread) the bridge only sets an
          atomic flag; a 60 Hz timer stores the flagged parameters. On the message thread the batch is posted at once.
          The bridge's own writes (a drag, an action) are stored at once, then each control bound to it is told.
        - Read-only names (addReadOnly) are not parameters: `publish` stores them; a program's write to one has no effect
          on the audio and stands until the next publish.

        Names: describe and connect accept a name with or without one leading `$` (a Slider or Select passes "$cutoff",
        a toggle item its bare item name "mute").

        Lifetime: make the bridge after the Panel and the processor, and destroy it before either. The constructor sets
        the bridge as the Panel's ValueBindings; the destructor removes it first (which drops every control's
        connection), then clears the Runtime's onStateWrite and host-owned names. Message thread only, except that a
        parameter may change on any thread. */
    class ParameterBridge final : public render::ValueBindings,
                                  private juce::Timer,
                                  private juce::AsyncUpdater
    {
    public:
        ParameterBridge (juce::AudioProcessor&, render::Panel&);
        ~ParameterBridge() override;

        /** Stores `value` under the read-only `name` (with or without `$`), only when the store holds something else, so
            an unchanged value posts and redraws nothing. `name` must have been passed to addReadOnly. */
        void publish (const juce::String& name, const juce::var& value);

        /** As publish, for many names at once: the changed ones are stored together, with one evaluation (final review I1). */
        void publish (const std::vector<std::pair<juce::String, juce::var>>& values);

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
        void deliver (Bound&);
        void flush();
        void timerCallback() override       { flush(); }
        void handleAsyncUpdate() override   { flush(); }

        render::Panel& panel;
        std::map<juce::String, std::unique_ptr<Bound>> bound;   // by store key ("$cutoff")
        juce::StringArray readOnly;                             // store keys

        JUCE_DECLARE_NON_COPYABLE (ParameterBridge)
    };
}
