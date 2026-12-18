#include <openui_audio/openui_audio.h>
#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Task 6L: in a row Stack, a component with a fixed design size (PadGrid, Knob) keeps its width; the fill-width ones
// (Card, SwitchGroup) take what is left. Run with the real standard components, no window.
namespace
{
    struct RowRig
    {
        RowRig()  { panel.setSize (960, 900); }

        void show (const juce::String& text)
        {
            panel.push (text);
            panel.end();
            panel.flushForTesting();
            fmPump();
            panel.flushForTesting();
        }

        juce::Component* find (const juce::String& statement)  { return panel.reconciler().find (statement); }

        audio::PadServices services;
        render::ComponentRegistry registry = makeRegistry();
        FmTools tools;
        render::Panel panel { registry, {}, tools };

    private:
        render::ComponentRegistry makeRegistry()
        {
            render::ComponentRegistry r;
            render::registerStandardComponents (r);
            audio::registerPadComponents (r, services);
            audio::registerKnob (r);
            audio::registerCardTitle (r);
            return r;
        }
    };

    juce::String sixteenPads()
    {
        juce::String s = "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n";

        for (int n = 1; n <= 16; ++n)
            s << "p" << n << " = Pad(" << n << ")\n";

        return s;
    }
}

struct RowLayoutTests : juce::UnitTest
{
    RowLayoutTests() : juce::UnitTest ("Row layout of fixed-size controls", "audio") {}

    void runTest() override
    {
        beginTest ("a PadGrid beside a Card keeps its 452 px; the Card takes the rest minus the gap");
        {
            RowRig r;
            r.show ("root = Stack([grid, card], \"row\")\ncard = Card([TextContent(\"Groove\")])\n" + sixteenPads());
            auto* grid = r.find ("grid");
            auto* card = r.find ("card");
            expect (grid != nullptr && card != nullptr, "both exist");

            if (grid != nullptr && card != nullptr)
            {
                expectEquals (grid->getWidth(), 452);
                expectEquals (card->getWidth(), r.find ("root")->getWidth() - 452 - 12);   // gap "m" is 12
                expectEquals (card->getX(), 452 + 12);
            }
        }

        beginTest ("a Knob beside a SwitchGroup keeps its preferred width");
        {
            RowRig r;
            r.show ("root = Stack([play, swing], \"row\")\n"
                    "play = SwitchGroup(\"transport\", [SwitchItem(\"Play\", \"\", \"seq_play\")], \"clear\")\n"
                    "swing = Knob($seq_swing, \"Swing\")\n");
            auto* swing = dynamic_cast<render::RenderedComponent*> (r.find ("swing"));
            expect (swing != nullptr, "the knob exists");

            if (swing != nullptr)
                expectEquals (swing->getWidth(), swing->getPreferredWidth (960));
        }

        beginTest ("fixed items wider than the row overflow it at full width; the others shrink to nothing");
        {
            RowRig r;
            r.panel.setSize (300, 900);   // 5 knobs at 64 px with gaps need about 380 px
            r.show ("root = Stack([k1, k2, k3, k4, k5, card], \"row\")\ncard = Card([TextContent(\"Groove\")])\n"
                    "k1 = Knob($seq_swing, \"A\")\nk2 = Knob($seq_swing, \"B\")\nk3 = Knob($seq_swing, \"C\")\n"
                    "k4 = Knob($seq_swing, \"D\")\nk5 = Knob($seq_swing, \"E\")\n");

            for (const auto* name : { "k1", "k2", "k3", "k4", "k5" })
            {
                auto* k = dynamic_cast<render::RenderedComponent*> (r.find (name));
                expect (k != nullptr, juce::String (name) + " exists");

                if (k != nullptr)
                    expectEquals (k->getWidth(), k->getPreferredWidth (300), juce::String (name) + " keeps its width");
            }

            auto* last = r.find ("k5");
            expect (last != nullptr && last->getRight() > r.find ("root")->getWidth(), "the fixed items overflow the row");
            auto* card = r.find ("card");
            expect (card != nullptr, "the Card exists");

            if (card != nullptr)
                expectEquals (card->getWidth(), 0, "the Card gets no width");
        }

        beginTest ("CardTitle prints its text in capitals in the Knob caption's font");
        {
            RowRig r;
            r.show ("root = CardTitle(\"Groove\")\n");
            auto* title = dynamic_cast<audio::CardTitle*> (r.find ("root"));
            expect (title != nullptr, "the title exists");

            if (title != nullptr)
            {
                expectEquals (title->shownText(), juce::String ("GROOVE"));
                const auto want = audio::captionFont (theme::themeOf (*title));
                const auto got = title->font();
                expect (got == want, "the same font as the Knob's name");
                expectEquals (got.getHeight(), want.getHeight());
                expect (title->getPreferredHeight (200) >= (int) std::ceil (want.getHeight()), "tall enough for a line");
            }
        }
    }
};

static RowLayoutTests rowLayoutTests;
