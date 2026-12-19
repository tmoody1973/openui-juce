#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

#include <limits>

using namespace openui;
using namespace openui::formtest;
using openui::audio::Meter;

namespace
{
    struct MeterRig
    {
        MeterRig()  { panel.setSize (420, 200); }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        void set (const juce::String& name, double dB)
        {
            panel.runtime().setState (name, dB);
            panel.flushForTesting();
            fmPump();
        }

        Meter* meter()  { return dynamic_cast<Meter*> (panel.reconciler().find ("root")); }

        render::ComponentRegistry registry = [] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerMeter (r); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };

    /** How many pixels of row `y` are the meter colour (green well above red, as on a near-black display). */
    int litInRow (const juce::Image& image, int y, juce::Colour meter)
    {
        int n = 0;

        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            n += (c.getGreen() > meter.getGreen() / 2 && c.getGreen() > c.getRed() + 20) ? 1 : 0;
        }

        return n;
    }
}

struct MeterTests : juce::UnitTest
{
    MeterTests() : juce::UnitTest ("Meter", "audio") {}

    void runTest() override
    {
        beginTest ("meter follows its variables");
        {
            MeterRig r;
            r.load ("$l = -12\n$r = -30\nroot = Meter($l, $r, \"Output\")\n");
            auto* m = r.meter();
            expect (m != nullptr, "root is a Meter");

            if (m == nullptr)
                return;

            expectEquals (m->labelText(), juce::String ("Output"));
            expectWithinAbsoluteError (m->levelDb (0), -12.0, 1.0e-9);
            expectWithinAbsoluteError (m->levelDb (1), -30.0, 1.0e-9);
            expectWithinAbsoluteError (m->fraction (0), 48.0 / 60.0, 1.0e-9);
            expectWithinAbsoluteError (m->fraction (1), 30.0 / 60.0, 1.0e-9);

            r.set ("$l", -6.0);
            expect (r.meter() == m, "the same component: updated, not rebuilt");
            expectWithinAbsoluteError (m->fraction (0), 54.0 / 60.0, 1.0e-9);

            // The host's floor for silence (-200 dB) and a clipped peak both stay on the track.
            r.set ("$l", -200.0);
            expectEquals (m->fraction (0), 0.0, "silence is empty");
            r.set ("$r", 3.0);
            expectEquals (m->fraction (1), 1.0, "over 0 dBFS is full");

            // A value of the wrong kind: either the renderer drops the call with a diagnostic, or the Meter is kept and shows nothing.
            // (A fresh variable: a re-parse keeps $l's stored value, so `$l = "loud"` would still read -200.)
            r.load ("$word = \"loud\"\nroot = Meter($word, -6)\n");

            if (auto* odd = r.meter())
            {
                logMessage ("text for left: kept, reads " + juce::String (odd->levelDb (0)) + " dB");
                expectEquals (odd->fraction (0), 0.0, "a value that is not a number shows nothing");
                expectEquals (odd->labelText(), juce::String());
            }
            else
            {
                logMessage ("text for left: dropped");
                expect (! r.panel.diagnostics().empty(), "a dropped Meter says why");
            }
        }

        beginTest ("meter paints its levels as bars in the meter colour");
        {
            MeterRig r;
            r.load ("root = Meter(-30, 0)\n");
            auto* m = r.meter();

            if (m == nullptr)
            {
                expect (false, "root is a Meter");
                return;
            }

            m->setSize (216, m->getPreferredHeight (216));
            const auto image = m->createComponentSnapshot (m->getLocalBounds(), false, 1.0f);
            const auto colour = theme::themeOf (*m).meter;
            int left = 0, right = 0;

            for (int y = 0; y < image.getHeight(); ++y)
            {
                const auto n = litInRow (image, y, colour);

                if (n > 0 && left == 0)
                    left = n;
                else if (n > 0 && right == 0 && n > left + 10)
                    right = n;
            }

            // An 8 px inset leaves a 200 px bar: half of it at -30 dB, all of it at 0 dB.
            expect (std::abs (left - 100) <= 2, "left bar half full: " + juce::String (left) + " px");
            expect (std::abs (right - 200) <= 2, "right bar full: " + juce::String (right) + " px");
        }

        beginTest ("meter fed NaN draws an empty bar and does not throw");
        {
            MeterRig r;
            r.load ("$l = 0\nroot = Meter($l, $l)\n");
            r.set ("$l", std::numeric_limits<double>::quiet_NaN());
            auto* m = r.meter();
            expect (m != nullptr, "root is a Meter");

            if (m != nullptr)
            {
                expectEquals (m->fraction (0), 0.0, "NaN is empty");
                expectEquals (m->fraction (1), 0.0, "on both channels");
                m->setSize (216, m->getPreferredHeight (216));
                const auto image = m->createComponentSnapshot (m->getLocalBounds(), false, 1.0f);
                int lit = 0;

                for (int y = 0; y < image.getHeight(); ++y)
                    lit += litInRow (image, y, theme::themeOf (*m).meter);

                expectEquals (lit, 0, "no meter colour drawn");
            }
        }
    }
};

static MeterTests meterTests;
