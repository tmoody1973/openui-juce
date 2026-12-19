#include <openui_juce/openui_juce.h>

using openui::render::ReplayPlayer;

class ReplayTests final : public juce::UnitTest
{
public:
    ReplayTests() : juce::UnitTest ("Replay player", "transport") {}

    void runTest() override
    {
        beginTest ("replay paces by time");
        {
            juce::String program;

            for (int i = 0; i < 1000; ++i)
                program << (char) ('a' + i % 26);

            juce::String got;
            int dones = 0;
            ReplayPlayer player ([&] (const juce::String& s) { got << s; }, [&] { ++dones; });

            const auto start = juce::Time::getMillisecondCounterHiRes();
            player.play (program, 2000.0);
            expect (player.isPlaying());

            while (dones == 0 && juce::Time::getMillisecondCounterHiRes() - start < 5000.0)
                pump (10);

            const auto seconds = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
            pump (150);                                   // a second onDone would show up here

            logMessage ("replay of 1,000 chars at 2,000 chars/s took " + juce::String (seconds, 3) + " s");
            expect (seconds >= 0.4 && seconds <= 0.8, "took " + juce::String (seconds, 3) + " s");
            expectEquals (got, program);
            expectEquals (dones, 1);
            expect (! player.isPlaying());
        }

        beginTest ("stop halts replay");
        {
            juce::String got;
            int dones = 0;
            ReplayPlayer player ([&] (const juce::String& s) { got << s; }, [&] { ++dones; });

            // 50 s of content: even a first tick at waitFor's 10 s deadline is owed only a fifth of it, so a slow machine
            // cannot finish the replay before stop() (review M9).
            const int total = 100000;
            player.play (juce::String::repeatedString ("x", total), 2000.0);
            waitFor ([&] { return got.length() > 0; });   // the first chunk, however slow the machine
            player.stop();
            const auto atStop = got.length();

            expect (atStop > 0 && atStop < total, "stopped part way: " + juce::String (atStop));
            expect (! player.isPlaying());
            pump (700);                                   // a running player would add about 1,400 characters here

            expectEquals (got.length(), atStop);
            expectEquals (dones, 0);
        }

        beginTest ("empty content finishes at once; play again restarts");
        {
            juce::String got;
            int dones = 0;
            ReplayPlayer player ([&] (const juce::String& s) { got << s; }, [&] { ++dones; });

            player.play ({}, 1000.0);
            waitFor ([&] { return dones > 0; });
            pump (50);                                    // a second onDone would show up here
            expectEquals (dones, 1);
            expect (got.isEmpty());

            player.play ("abc", 100000.0);
            waitFor ([&] { return dones > 1; });
            pump (50);
            expectEquals (got, juce::String ("abc"));
            expectEquals (dones, 2);
        }
    }

private:
    static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    // Pumps until `done()` or a generous deadline: a slow CI runner delays timers, it must not fail the test.
    static void waitFor (const std::function<bool()>& done)
    {
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 10000.0;

        while (! done() && juce::Time::getMillisecondCounterHiRes() < deadline)
            pump (5);
    }
};

static ReplayTests replayTests;
