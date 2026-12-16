#include <juce_core/juce_core.h>
#include <csignal>

// Runs every registered juce::UnitTest; exits non-zero if any expectation failed.
int main()
{
    std::signal (SIGPIPE, SIG_IGN);   // the loopback server writes to peers that cancelled on purpose

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
