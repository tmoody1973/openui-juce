#pragma once

#include <juce_events/juce_events.h>
#include <functional>

namespace openui::render
{
    /** Streams a recorded reply to `onText` at a chosen rate, with no network. Message thread only.
        It owes `charsPerSecond * elapsed` characters on each tick (elapsed time, not tick count: timers run late),
        emits the whole characters owed and carries the fraction. `onDone` runs once, when the content is used up. */
    class ReplayPlayer final : private juce::Timer
    {
    public:
        /** `onText` gets each run of characters (hand it to Panel::push); `onDone` follows the last (Panel::end). Both run
            on the message thread, from the player's timer, so whatever they touch must live as long as the player. */
        ReplayPlayer (std::function<void (const juce::String&)> onText, std::function<void()> onDone);

        /** Stops: no callback runs once it returns. */
        ~ReplayPlayer() override { stopTimer(); }

        /** Starts over from the first character; a replay already running is dropped without `onDone`. */
        void play (const juce::String& content, double charsPerSecond);

        /** Halts: no further `onText`, no `onDone`. */
        void stop();

        bool isPlaying() const { return isTimerRunning(); }

    private:
        void timerCallback() override;

        std::function<void (const juce::String&)> text;
        std::function<void()> done;
        juce::String program;
        double rate = 0, owed = 0, lastTickMs = 0;
        int position = 0;
    };
}
