#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

namespace
{
    render::ComponentRegistry progressRegistry()
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);
        audio::registerProgress (r);
        return r;
    }

    struct ProgressRig
    {
        ProgressRig()  { panel.setSize (420, 200); }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        audio::Progress* bar (const juce::String& statement = "root")
        {
            return dynamic_cast<audio::Progress*> (panel.reconciler().find (statement));
        }

        render::ComponentRegistry registry = progressRegistry();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };
}

struct ProgressTests : juce::UnitTest
{
    ProgressTests() : juce::UnitTest ("Progress", "audio") {}

    void runTest() override
    {
        beginTest ("progress shows value of max");
        {
            ProgressRig r;
            r.load ("root = Progress(7.6, 26, \"Seconds left\")\n");
            auto* bar = r.bar();
            expect (bar != nullptr, "root is a Progress");

            if (bar == nullptr)
                return;

            expectWithinAbsoluteError (bar->fraction(), 7.6 / 26.0, 1.0e-9);
            expectEquals (bar->labelText(), juce::String ("Seconds left"));
            expectEquals (bar->valueText(), juce::String ("7.6 of 26"));

            // A computed or bound value: it follows the variable, in place.
            r.load ("$left = 5\nroot = Progress($left, 26)\n");
            auto* same = r.bar();
            expect (same != nullptr, "still a Progress");
            expectWithinAbsoluteError (same->fraction(), 5.0 / 26.0, 1.0e-9);
            r.panel.runtime().setState ("$left", 13.0);
            r.panel.flushForTesting();
            fmPump();
            expect (r.bar() == same, "the same component: updated, not rebuilt");
            expectWithinAbsoluteError (same->fraction(), 0.5, 1.0e-9);
            expectEquals (same->valueText(), juce::String ("13 of 26"));
            expectEquals (same->labelText(), juce::String());

            // Values out of range or unusable: the bar never leaves its track.
            r.panel.runtime().setState ("$left", 40.0);
            r.panel.flushForTesting();
            fmPump();
            expectEquals (same->fraction(), 1.0, "over max is full");
            r.panel.runtime().setState ("$left", -3.0);
            r.panel.flushForTesting();
            fmPump();
            expectEquals (same->fraction(), 0.0, "below zero is empty");
            r.load ("root = Progress(5, 0)\n");
            expectEquals (r.bar()->fraction(), 0.0, "max 0 is empty");
        }

        beginTest ("progress paints a hairline track and a graphite fill");
        {
            ProgressRig r;
            r.load ("root = Progress(13, 26, \"Seconds left\")\n");
            auto* bar = r.bar();

            if (bar == nullptr)
            {
                expect (false, "root is a Progress");
                return;
            }

            bar->setSize (200, bar->getPreferredHeight (200));
            const auto image = bar->createComponentSnapshot (bar->getLocalBounds());
            const auto& t = theme::themeOf (*bar);
            const auto y = bar->getHeight() - 3;
            expect (image.getPixelAt (20, y) == t.key, "the left half is graphite: " + image.getPixelAt (20, y).toString());
            expect (image.getPixelAt (180, y) == t.hairline, "the right half is the hairline track: " + image.getPixelAt (180, y).toString());
        }
    }
};

static ProgressTests progressTests;
