#pragma once

#include <juce_core/juce_core.h>

// Which registered UnitTests a plain `render_tests` run (no `--test`) runs. Main.cpp runs this list and
// GallerySmokeTests asserts on it, so the rule has one home.

namespace openui::tests
{
    /** The category of a test that writes pictures for a person to look at (the contact sheet). It runs only when asked for by name. */
    inline const juce::String snapshotsCategory { "snapshots" };

    inline juce::Array<juce::UnitTest*> defaultRunTests()
    {
        juce::Array<juce::UnitTest*> run;

        for (auto* t : juce::UnitTest::getAllTests())
            if (t->getCategory() != snapshotsCategory)
                run.add (t);

        return run;
    }
}
