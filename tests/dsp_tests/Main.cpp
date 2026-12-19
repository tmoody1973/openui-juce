#include <juce_core/juce_core.h>
#include "../ConsoleRunner.h"
#include <juce_events/juce_events.h>
#include <cstdio>

// Runs every registered juce::UnitTest, or only those named by `--test "<name>"`.
// Exits non-zero if any expectation failed or if a named test does not exist.
int main (int argc, char** argv)
{
    ConsoleRunner runner;
    runner.setAssertOnFailure (false);

    juce::String filter;

    for (int i = 1; i + 1 < argc; ++i)
        if (juce::String (argv[i]) == "--test")
            filter = argv[i + 1];

    if (filter.isEmpty())
    {
        runner.runAllTests();
    }
    else
    {
        juce::Array<juce::UnitTest*> chosen;

        for (auto* t : juce::UnitTest::getAllTests())
            if (t->getName() == filter)
                chosen.add (t);

        if (chosen.isEmpty())
        {
            std::fprintf (stderr, "No test named \"%s\"\n", filter.toRawUTF8());
            return 2;
        }

        runner.runTests (chosen);
    }

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    // The engine's AudioProcessorGraph creates the MessageManager on this thread (juce_AudioProcessorGraph.cpp:1965);
    // delete it so the leak detector stays quiet.
    juce::MessageManager::deleteInstance();

    return failures == 0 ? 0 : 1;
}
