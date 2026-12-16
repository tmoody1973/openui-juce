#include <juce_gui_basics/juce_gui_basics.h>

// Runs every registered juce::UnitTest with the GUI subsystem alive (the Panel is a Component; no window is opened).
// Exits non-zero if any expectation failed. A JUCE assertion fails the CTest entry through its output.
int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runAllTests();

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
