#include <juce_gui_basics/juce_gui_basics.h>
#include "../ConsoleRunner.h"
#include <csignal>

// Runs every registered juce::UnitTest; exits non-zero if any expectation failed.
int main()
{
    juce::ScopedJuceInitialiser_GUI gui;   // ReplayPlayer is a Timer: it needs the message loop
   #ifdef SIGPIPE   // POSIX only: MSVC has no SIGPIPE
    std::signal (SIGPIPE, SIG_IGN);   // the loopback server writes to peers that cancelled on purpose
   #endif

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
