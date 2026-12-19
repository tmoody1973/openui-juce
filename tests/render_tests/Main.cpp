#include <juce_gui_basics/juce_gui_basics.h>
#include "../ConsoleRunner.h"

#include "DefaultRun.h"

#include <iostream>

// Runs every registered juce::UnitTest with the GUI subsystem alive; exits non-zero if any
// expectation failed. A JUCE assertion fails the CTest entry through its output (tests/CMakeLists.txt).
// `render_tests --test "<name>"` runs only the UnitTests whose getName() equals <name> (UnitTestRunner::
// runTestsWithName); a name no test has is an error, so a typo cannot pass as an empty run. With no `--test` it runs every
// test except the "snapshots" category (DefaultRun.h): the contact sheet only runs when asked for by name.
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);

    if (argc >= 3 && juce::String (argv[1]) == "--test")
    {
        const auto name = juce::String::fromUTF8 (argv[2]);
        bool known = false;

        for (auto* t : juce::UnitTest::getAllTests())
            known = known || t->getName() == name;

        if (! known)
        {
            std::cerr << "no UnitTest is named \"" << name << "\"" << std::endl;
            return 2;
        }

        runner.runTestsWithName (name);
    }
    else
    {
        runner.runTests (openui::tests::defaultRunTests());
    }

    int failures = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    return failures == 0 ? 0 : 1;
}
