#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;
using openui::audio::Spectrum;

namespace
{
    struct SpectrumRig
    {
        SpectrumRig()  { panel.setSize (420, 200); }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        Spectrum* spectrum()  { return dynamic_cast<Spectrum*> (panel.reconciler().find ("root")); }

        render::ComponentRegistry registry = [] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerSpectrum (r); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };

    /** 64 bands as an OpenUI Lang list: the low half at `low` dB, the high half at `high` dB. */
    juce::String bandList (double low, double high)
    {
        juce::StringArray values;

        for (int i = 0; i < 64; ++i)
            values.add (juce::String (i < 32 ? low : high));

        return "[" + values.joinIntoString (", ") + "]";
    }

    /** The meter-colour pixels in columns [x0, x1) of `image`, and the highest row any of them reaches. */
    struct Lit { int count = 0, top = 1 << 20; };

    Lit litIn (const juce::Image& image, int x0, int x1, juce::Colour meter)
    {
        Lit lit;

        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = x0; x < x1; ++x)
            {
                const auto c = image.getPixelAt (x, y);

                if (c.getGreen() > meter.getGreen() / 2 && c.getGreen() > c.getRed() + 20)
                {
                    ++lit.count;
                    lit.top = std::min (lit.top, y);
                }
            }

        return lit;
    }
}

struct SpectrumTests : juce::UnitTest
{
    SpectrumTests() : juce::UnitTest ("Spectrum", "audio") {}

    void runTest() override
    {
        beginTest ("spectrum draws the bands");
        {
            SpectrumRig r;
            r.load ("$s = " + bandList (0.0, -200.0) + "\nroot = Spectrum($s)\n");
            auto* s = r.spectrum();
            expect (s != nullptr, "root is a Spectrum");

            if (s == nullptr)
                return;

            expectEquals ((int) s->bands().size(), 64);

            if (s->bands().size() == 64)
                expect (juce::exactlyEqual (s->bands()[0], 0.0) && juce::exactlyEqual (s->bands()[63], -200.0), "the bands as given");

            s->setSize (272, s->getPreferredHeight (272));
            const auto colour = theme::themeOf (*s).meter;
            auto image = s->createComponentSnapshot (s->getLocalBounds(), false, 1.0f);
            const auto low = litIn (image, 0, s->getWidth() / 2, colour);
            const auto high = litIn (image, s->getWidth() / 2, s->getWidth(), colour);
            expect (low.count > 0 && low.top <= 10, "the low half at 0 dB reaches the top of the display: top row " + juce::String (low.top));
            expectEquals (high.count, 0, "the high half at -200 dB draws nothing");

            // It follows the variable in place: the halves swap.
            r.panel.runtime().setState ("$s", juce::JSON::parse (bandList (-200.0, -36.0)));
            r.panel.flushForTesting();
            fmPump();
            expect (r.spectrum() == s, "the same component: updated, not rebuilt");
            image = s->createComponentSnapshot (s->getLocalBounds(), false, 1.0f);
            const auto lowAfter = litIn (image, 0, s->getWidth() / 2, colour);
            const auto highAfter = litIn (image, s->getWidth() / 2, s->getWidth(), colour);
            expectEquals (lowAfter.count, 0, "the low half is now silent");
            expect (highAfter.count > 0 && highAfter.top > s->getHeight() / 3 && highAfter.top < s->getHeight() * 2 / 3,
                    "the high half at -36 dB (half the scale) reaches mid height: top row " + juce::String (highAfter.top));
        }

        beginTest ("spectrum with no list draws an empty display and does not throw");
        {
            SpectrumRig r;
            r.load ("root = Spectrum(3)\n");

            // Either the renderer drops the call with a diagnostic, or the Spectrum is kept with no bands and draws nothing.
            if (auto* s = r.spectrum())
            {
                logMessage ("a number for value: kept");
                expect (s->bands().empty(), "no bands");
                s->setSize (200, 72);
                expectEquals (litIn (s->createComponentSnapshot (s->getLocalBounds(), false, 1.0f), 0, 200, theme::themeOf (*s).meter).count, 0);
            }
            else
            {
                logMessage ("a number for value: dropped");
                expect (! r.panel.diagnostics().empty(), "a dropped Spectrum says why");
            }
        }
    }
};

static SpectrumTests spectrumTests;
