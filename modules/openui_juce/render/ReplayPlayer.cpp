#include "ReplayPlayer.h"

namespace openui::render
{
    ReplayPlayer::ReplayPlayer (std::function<void (const juce::String&)> onText, std::function<void()> onDone)
        : text (std::move (onText)), done (std::move (onDone)) {}

    void ReplayPlayer::play (const juce::String& content, double charsPerSecond)
    {
        program = content;
        rate = charsPerSecond;
        owed = 0;
        position = 0;
        lastTickMs = juce::Time::getMillisecondCounterHiRes();
        startTimerHz (60);
    }

    void ReplayPlayer::stop()
    {
        stopTimer();
    }

    void ReplayPlayer::timerCallback()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        owed += rate * (now - lastTickMs) / 1000.0;
        lastTickMs = now;
        const auto count = (int) owed;
        owed -= count;

        if (count > 0 && position < program.length())
        {
            const auto end = juce::jmin (program.length(), position + count);
            const auto chunk = program.substring (position, end);
            position = end;

            if (text != nullptr)
                text (chunk);

            if (! isTimerRunning())     // onText stopped or restarted us
                return;
        }

        if (position >= program.length())
        {
            stopTimer();                // before onDone, which may call play() again

            if (done != nullptr)
                done();
        }
    }
}
