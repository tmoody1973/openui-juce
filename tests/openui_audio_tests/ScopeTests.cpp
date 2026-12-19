#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;
using openui::audio::Scope;

namespace
{
    struct ScopeRig
    {
        ScopeRig()  { panel.setSize (300, 120); }

        void load()
        {
            panel.push ("scope = Scope()\nroot = Stack([scope])\n");
            panel.end();
            panel.flushForTesting();
            fmPump();
            panel.flushForTesting();
        }

        Scope* scope()  { return dynamic_cast<Scope*> (panel.reconciler().find ("scope")); }

        /** The scope as pixels: how many are the theme's meter colour and the rows they span. */
        struct Trace { int count = 0, minY = 1 << 20, maxY = -1; };

        Trace trace (Scope& s)
        {
            const auto image = s.createComponentSnapshot (s.getLocalBounds(), false, 1.0f);
            const auto meter = theme::themeOf (s).meter;
            Trace t;

            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto c = image.getPixelAt (x, y);

                    // The meter colour is green-teal on a near-black display; a half-covered edge pixel of a 1.5 px line still shows green.
                    if (c.getGreen() > meter.getGreen() / 2 && c.getGreen() > c.getRed() + 20)
                    {
                        ++t.count;
                        t.minY = std::min (t.minY, y);
                        t.maxY = std::max (t.maxY, y);
                    }
                }

            return t;
        }

        std::vector<float> published = std::vector<float> (audio::Scope::numSamples, 0.0f);
        int asked = 0;
        audio::ScopeServices services = [this] { audio::ScopeServices s; s.copySamples = [this] (float* dest, int n) { ++asked; std::copy (published.begin(), published.begin() + n, dest); }; return s; }();
        render::ComponentRegistry registry = [this] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerScope (r, services); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };
}

struct ScopeTests : juce::UnitTest
{
    ScopeTests() : juce::UnitTest ("Scope", "audio") {}

    void runTest() override
    {
        beginTest ("scope draws the published samples");
        {
            ScopeRig r;

            for (int i = 0; i < Scope::numSamples; ++i)
                r.published[(size_t) i] = 0.8f * std::sin (juce::MathConstants<float>::twoPi * 4.0f * (float) i / (float) Scope::numSamples);

            r.load();
            auto* s = r.scope();
            expect (s != nullptr, "mounted");

            if (s == nullptr)
                return;

            s->setSize (300, 72);
            s->refresh();
            expect (r.asked >= 1, "it asked the host for samples");
            expectEquals ((int) s->drawn().size(), (int) Scope::numSamples);

            for (int i = 0; i < Scope::numSamples; ++i)
                if (! juce::exactlyEqual (s->drawn()[(size_t) i], r.published[(size_t) i]))
                {
                    expect (false, "drawn sample " + juce::String (i) + " is the published one");
                    break;
                }

            const auto t = r.trace (*s);
            expect (t.count > 150 && t.maxY - t.minY > 30, "a loud sine puts a tall trace of meter colour on the display: " + juce::String (t.count) + " px, rows " + juce::String (t.minY) + " to " + juce::String (t.maxY));
        }

        beginTest ("scope on silence draws a flat line, not a signal");
        {
            ScopeRig r;
            r.load();
            auto* s = r.scope();
            expect (s != nullptr, "mounted");

            if (s != nullptr)
            {
                s->setSize (300, 72);
                s->refresh();
                const auto t = r.trace (*s);
                expect (t.count > 0 && t.maxY - t.minY <= 3, "just the centre line: " + juce::String (t.count) + " px, rows " + juce::String (t.minY) + " to " + juce::String (t.maxY));
            }
        }

        beginTest ("scope with no host function shows its display and does not throw");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            audio::ScopeServices none;
            audio::registerScope (registry, none);
            FmTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 120);
            panel.push ("scope = Scope()\nroot = Stack([scope])\n");
            panel.end();
            panel.flushForTesting();
            fmPump();
            auto* s = dynamic_cast<Scope*> (panel.reconciler().find ("scope"));
            expect (s != nullptr, "mounted");

            if (s != nullptr)
                s->refresh();
        }
    }
};

static ScopeTests scopeTests;
