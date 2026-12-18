#pragma once

#include <openui_juce/openui_juce.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>

namespace openui::audio
{
    /** What a Keyboard needs from the host. Must outlive every Keyboard. */
    struct KeyboardServices
    {
        /** Plays MIDI `note` at `velocity` (1 to 127; 0 = note off) on MIDI `channel` (2 to 4 for synths 1 to 3, spec 2.2).
            Called on the message thread; the host forwards it to the audio thread through its own lock-free queue. */
        std::function<void (int note, int velocity, int channel)> post;
    };

    /** `Keyboard(device)`: an on-screen keyboard, two octaves (14 white keys) across the width, for one synth. `device` is "synth1" to
        "synth3"; synth n plays on MIDI channel n + 1. Registered through the same API a third party would use (R11). */
    void registerKeyboard (render::ComponentRegistry&, KeyboardServices&);

    /** The keyboard. Public so a host or test can ask what it shows. It is a wrapper round a juce::MidiKeyboardComponent whose
        MidiKeyboardState is only ever listened to on the message thread (a click is the message thread): the state is never handed
        to anything that processes MIDI, and the audio thread never sees it. It takes no keyboard focus and maps no computer keys,
        so Sixteen's own pad keys (PadKeys) are never taken from the window. */
    class Keyboard final : public render::RenderedComponent, private juce::MidiKeyboardStateListener
    {
    public:
        explicit Keyboard (KeyboardServices&);
        ~Keyboard() override;

        /** 2 to 4 for "synth1" to "synth3", 0 for a device this keyboard does not know (it plays nothing). */
        int channel() const  { return channelNumber; }

        /** The lowest note of the two octaves (C1 in JUCE's naming, where middle C is C3). */
        static constexpr int lowestNote() noexcept  { return 36; }

        juce::MidiKeyboardComponent& keyboard()  { return keys; }
        juce::MidiKeyboardState& midiState()      { return state; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void resized() override;
        void lookAndFeelChanged() override;
        void parentHierarchyChanged() override;

    private:
        void releaseHeldKeys();
        void handleNoteOn (juce::MidiKeyboardState*, int midiChannel, int note, float velocity) override;
        void handleNoteOff (juce::MidiKeyboardState*, int midiChannel, int note, float velocity) override;
        void applyColours();

        KeyboardServices& services;
        int channelNumber = 0;
        juce::MidiKeyboardState state;   // before `keys`: destroyed after it
        juce::MidiKeyboardComponent keys { state, juce::MidiKeyboardComponent::horizontalKeyboard };
    };
}
