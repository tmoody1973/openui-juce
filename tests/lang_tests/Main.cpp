#include <juce_core/juce_core.h>
#include "../ConsoleRunner.h"

// Runs every registered juce::UnitTest; exits non-zero if any expectation failed.
int main()
{
    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
