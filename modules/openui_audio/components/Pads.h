#pragma once

#include <openui_juce/openui_juce.h>

#include <array>
#include <functional>

namespace openui::audio
{
    /** Which pads are lit by something other than their own mouse (message thread only). Pads follow it. */
    class PadActivity
    {
    public:
        struct Listener
        {
            virtual ~Listener() = default;
            virtual void padActivityChanged (int pad, bool down) = 0;
        };

        /** `pad` is 1 to 16; anything else is ignored. Listeners hear only a real change. */
        void set (int pad, bool down);
        bool isDown (int pad) const;

        void addListener (Listener* l)     { listeners.add (l); }
        void removeListener (Listener* l)  { listeners.remove (l); }

    private:
        std::array<bool, 16> down {};
        juce::ListenerList<Listener> listeners;
    };

    /** What the pads need from the host. Must outlive every Pad. All members are optional. */
    struct PadServices
    {
        /** Plays MIDI `note` at `velocity` (0 = note off). Called on the message thread; the host forwards it to the audio
            thread through its own lock-free queue. A Pad never touches the processor. */
        std::function<void (int note, int velocity)> post;

        /** The name of the sound loaded on pad 1 to 16, shown when the program gives no label. */
        std::function<juce::String (int pad)> soundName;

        PadActivity* activity = nullptr;

        /** How many pads the grid shows now. Called inside a reconcile pass, only when the number changes; it must not
            call into the Panel or the runtime (no push, end or set). */
        std::function<void (int padsShown)> onPadsShown;
    };

    /** `Pad` and `PadGrid`, registered through the same API a third party would use (R11). */
    void registerPadComponents (render::ComponentRegistry&, PadServices&);

    /** "kick_deep" -> "Kick deep": how a kit manifest name reads on a pad. */
    juce::String kitDisplayName (const juce::String& manifestName);

    /** One drum pad. Public so a host or test can ask what a pad shows. */
    class Pad final : public render::RenderedComponent, private PadActivity::Listener, private juce::Timer
    {
    public:
        explicit Pad (PadServices&);
        ~Pad() override;

        /** 1 to 16, or 0 when the program gave none that is a whole number. */
        int number() const  { return padNumber; }
        bool isHeld() const;
        juce::String labelText() const;
        bool isArriving() const  { return arriving; }

        /** The grid marks its newest pad while the reply streams. */
        void setArriving (bool);

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

        /** Set by the grid that mounts this pad: asked to re-read the pad numbers when this one's changes. */
        std::function<void()> onNumberChanged;

        static constexpr int minimumLitMs = 80;

    private:
        void padActivityChanged (int pad, bool down) override;
        void timerCallback() override;
        void light();

        PadServices& services;
        int padNumber = 0;
        juce::String labelProp;
        int heldNote = 0;   // the MIDI note the open mouse press started, 0 when none
        bool arriving = false, mouseHeld = false, activityHeld = false;
        double litSince = -1.0e9;   // ms, juce::Time::getMillisecondCounterHiRes
    };
}
