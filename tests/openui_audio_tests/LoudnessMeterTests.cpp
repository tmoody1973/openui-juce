#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

#include <limits>

using namespace openui;
using namespace openui::formtest;

namespace
{
    struct LoudnessRig
    {
        LoudnessRig()  { panel.setSize (420, 200); }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        void set (const juce::String& name, double value)
        {
            panel.runtime().setState (name, value);
            panel.flushForTesting();
            fmPump();
        }

        audio::LoudnessMeter* meter()  { return dynamic_cast<audio::LoudnessMeter*> (panel.reconciler().find ("root")); }

        render::ComponentRegistry registry = [] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerLoudnessMeter (r); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };

    /** How many pixels of row `y` are the meter colour (green well above red, as on a near-black display). */
    int loudLitInRow (const juce::Image& image, int y, juce::Colour meter)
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

struct LoudnessMeterTests : juce::UnitTest
{
    LoudnessMeterTests() : juce::UnitTest ("LoudnessMeter", "audio") {}

    void runTest() override
    {
        beginTest ("loudness meter follows the loudness variables");
        {
            LoudnessRig r;
            r.load ("$m = -18.24\n$s = -19\n$i = -23.06\n$tp = -1.31\nroot = LoudnessMeter($m, $s, $i, $tp, \"Loudness\")\n");
            auto* m = r.meter();
            expect (m != nullptr, "root is a LoudnessMeter");

            if (m == nullptr)
                return;

            expectEquals (m->labelText(), juce::String ("Loudness"));
            expectEquals (m->readoutText(), juce::String ("M -18.2  S -19.0  I -23.1 LUFS  TP -1.3 dBTP"));
            expectWithinAbsoluteError (m->fraction(), (60.0 - 18.24) / 60.0, 1.0e-9);   // the bar is momentary loudness

            r.set ("$m", -30.0);
            expect (r.meter() == m, "the same component: updated, not rebuilt");
            expectWithinAbsoluteError (m->fraction(), 0.5, 1.0e-9);

            // Silence: the host's loudness is -inf (and a value that is not a number is shown the same way): two dashes, an empty bar.
            r.set ("$m", -std::numeric_limits<double>::infinity());
            r.set ("$i", std::numeric_limits<double>::quiet_NaN());
            expectEquals (m->fraction(), 0.0, "silence is empty");
            expectEquals (m->readoutText(), juce::String ("M --  S -19.0  I -- LUFS  TP -1.3 dBTP"));

            r.set ("$m", 3.0);
            expectEquals (m->fraction(), 1.0, "over 0 LUFS is full");
        }

        beginTest ("loudness meter paints its bar in the meter colour");
        {
            LoudnessRig r;
            r.load ("root = LoudnessMeter(-30, -30, -30, -10)\n");
            auto* m = r.meter();

            if (m == nullptr)
            {
                expect (false, "root is a LoudnessMeter");
                return;
            }

            const auto width = m->getPreferredWidth (1000);
            m->setSize (width, m->getPreferredHeight (width));
            const auto image = m->createComponentSnapshot (m->getLocalBounds(), false, 1.0f);
            int widest = 0;

            for (int y = 0; y < image.getHeight(); ++y)
                widest = std::max (widest, loudLitInRow (image, y, theme::themeOf (*m).meter));

            // An 8 px inset each side; -30 LUFS on a -60 to 0 scale fills half the bar.
            const auto half = (width - 16) / 2;
            expect (std::abs (widest - half) <= 2, "bar half full: " + juce::String (widest) + " px of " + juce::String (half));
        }
    }
};

static LoudnessMeterTests loudnessMeterTests;
