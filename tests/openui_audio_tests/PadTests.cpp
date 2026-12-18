#include <openui_audio/openui_audio.h>
#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;
using openui::audio::Pad;
using openui::audio::PadActivity;
using openui::audio::PadServices;

namespace
{
    struct PostedNote { int note, velocity; };

    /** A Panel over the standard components plus Pad and PadGrid. No window is shown. */
    struct PadRig
    {
        PadRig()  { panel.setSize (420, 640); }

        void push (const juce::String& text)
        {
            panel.push (text);
            panel.flushForTesting();
        }

        void finish()
        {
            panel.end();
            panel.flushForTesting();
            fmPump();
            panel.flushForTesting();
        }

        Pad* pad (const juce::String& statement)  { return dynamic_cast<Pad*> (panel.reconciler().find (statement)); }

        /** The bounds of `statement`'s pad as the root grid sees them. */
        juce::Rectangle<int> bounds (const juce::String& statement)
        {
            auto* p = pad (statement);
            return p != nullptr ? p->getBounds() : juce::Rectangle<int>();
        }

        static void mouse (Pad& p, float y, bool down)
        {
            const juce::Point<float> pos { 5.0f, y };
            const auto now = juce::Time::getCurrentTime();
            juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f,
                                0.0f, 0.0f, &p, &p, now, pos, now, 1, false);

            if (down)
                p.mouseDown (e);
            else
                p.mouseUp (e);
        }

        // Member order matters: the registry is filled before the Panel reads it.
        std::vector<PostedNote> posted;
        std::vector<int> shownCounts;
        PadActivity activity;
        PadServices services = makeServices();
        render::ComponentRegistry registry = makeRegistry();
        FmTools tools;
        render::Panel panel { registry, {}, tools };

    private:
        PadServices makeServices()
        {
            PadServices s;
            s.post = [this] (int note, int velocity) { posted.push_back ({ note, velocity }); };
            s.soundName = [] (int pad) { return pad == 1 ? juce::String ("Kick deep") : juce::String ("Sound ") + juce::String (pad); };
            s.activity = &activity;
            s.onPadsShown = [this] (int n) { shownCounts.push_back (n); };
            return s;
        }

        render::ComponentRegistry makeRegistry()
        {
            render::ComponentRegistry r;
            render::registerStandardComponents (r);
            audio::registerPadComponents (r, services);
            return r;
        }
    };

    juce::String problemText (const std::vector<lang::Diagnostic>& ds)
    {
        juce::StringArray out;

        for (const auto& d : ds)
            out.add (d.code + ": " + d.message);

        return out.joinIntoString (" | ");
    }
}

struct PadTests : juce::UnitTest
{
    PadTests() : juce::UnitTest ("Pad and PadGrid", "audio") {}

    void runTest() override
    {
        beginTest ("pads placed by their own number");
        {
            PadRig r;
            r.push ("root = PadGrid([b, a])\na = Pad(1)\nb = Pad(16)\n");
            r.finish();
            auto* a = r.pad ("a");
            auto* b = r.pad ("b");
            expect (a != nullptr && b != nullptr, "both pads exist");

            if (a != nullptr && b != nullptr)
            {
                const auto grid = a->getParentComponent();
                expect (grid != nullptr && b->getParentComponent() == grid, "both sit in the grid");
                expect (a->getX() == 0 && a->getBottom() == grid->getHeight(), "pad 1 is in the bottom-left cell: " + a->getBounds().toString());
                expect (b->getY() == 0 && grid->getWidth() - b->getRight() <= 3, "pad 16 is in the top-right cell: " + b->getBounds().toString());
                expectEquals (a->getWidth(), a->getHeight(), "cells are square");
            }
        }

        beginTest ("grid fills in while streaming");
        {
            PadRig r;
            juce::String program = "root = PadGrid([";

            for (int n = 1; n <= 16; ++n)
                program << "p" << n << (n < 16 ? ", " : "])\n");

            r.push (program);
            std::vector<Pad*> seen;

            for (int n = 1; n <= 16; ++n)
            {
                r.push ("p" + juce::String (n) + " = Pad(" + juce::String (n) + ")\n");
                seen.push_back (r.pad ("p" + juce::String (n)));
                expect (seen.back() != nullptr, "p" + juce::String (n) + " exists");
            }

            std::vector<int> distinct;

            for (int c : r.shownCounts)
                if (distinct.empty() || distinct.back() != c)
                    distinct.push_back (c);

            juce::StringArray got;

            for (int c : distinct)
                got.add (juce::String (c));

            expectEquals (got.joinIntoString (","), juce::String ("0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16"), "the grid reports each pad as it arrives");

            for (int n = 1; n <= 16; ++n)
                expect (r.pad ("p" + juce::String (n)) == seen[(size_t) (n - 1)], "p" + juce::String (n) + " was not rebuilt");

            expect (seen[15]->isArriving(), "the newest pad is arriving while the reply streams");
            expect (! seen[0]->isArriving(), "an older pad is not");
            r.finish();
            expect (! seen[15]->isArriving(), "nothing arrives once the reply ends");
        }

        beginTest ("a wide panel keeps the grid 452 px, top-left");
        {
            PadRig r;
            r.panel.setSize (1200, 900);   // the Panel stretches its root to the full width
            r.push ("root = PadGrid([a, b])\na = Pad(1)\nb = Pad(16)\n");
            r.finish();
            const auto a = r.bounds ("a"), b = r.bounds ("b");
            expect (a.getWidth() == 111 && a.getHeight() == 111, "2-pads.html: (452 - 3 x 2) / 4 px pads: " + a.toString());
            expect (b.getTopLeft() == juce::Point<int> (3 * 113, 0), "pad 16 top-right of the 452 px grid: " + b.toString());
            expect (a.getBottom() == 4 * 111 + 3 * 2, "pad 1 bottom-left: " + a.toString());
        }

        beginTest ("empty cells stay empty");
        {
            PadRig r;
            r.push ("root = PadGrid([a])\na = Pad(6)\n");
            r.finish();
            auto* grid = r.pad ("a") != nullptr ? r.pad ("a")->getParentComponent() : nullptr;
            expect (grid != nullptr && grid->getNumChildComponents() == 1, "only the written pad is a child");
        }

        beginTest ("bad and duplicate numbers are dropped");
        {
            PadRig r;
            r.push ("root = PadGrid([a, b, c, d])\na = Pad(3)\nb = Pad(17)\nc = Pad(3, \"again\")\nd = Pad(4)\n");
            r.finish();
            expect (r.pad ("a")->getParentComponent() != nullptr, "the first pad 3 is shown");
            expect (r.pad ("d")->getParentComponent() != nullptr, "pad 4 is shown");
            expect (r.pad ("b")->getParentComponent() == nullptr, "pad 17 is not shown");
            expect (r.pad ("c")->getParentComponent() == nullptr, "the second pad 3 is not shown");
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 2, problemText (r.panel.runtime().actionErrors()));
            expectEquals (r.shownCounts.back(), 2);
        }

        // Ruling R10: a half-written statement (`p10 = Pad(1`) is not a problem; the grid reports only once the reply ends.
        const auto sixteenPads = [] (bool duplicateThree)
        {
            juce::String program = "root = PadGrid([";

            for (int n = 1; n <= 16; ++n)
                program << "p" << n << (n < 16 ? ", " : (duplicateThree ? ", again])\n" : "])\n"));

            for (int n = 1; n <= 16; ++n)
                program << "p" << n << " = Pad(" << n << ")\n";

            return duplicateThree ? program + "again = Pad(3)\n" : program;
        };

        beginTest ("streamed a character at a time, a full grid reports nothing");
        {
            PadRig r;

            for (auto c : sixteenPads (false))
                r.push (juce::String::charToString (c));

            r.finish();
            expectEquals (r.shownCounts.back(), 16);
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 0, problemText (r.panel.runtime().actionErrors()));
        }

        beginTest ("streamed a character at a time, a real duplicate reports once");
        {
            PadRig r;

            for (auto c : sixteenPads (true))
                r.push (juce::String::charToString (c));

            expectEquals ((int) r.panel.runtime().actionErrors().size(), 0, "nothing while the reply streams");
            r.finish();
            expectEquals (r.shownCounts.back(), 16);
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 1, problemText (r.panel.runtime().actionErrors()));
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 1, "still once");
        }

        beginTest ("a second PadGrid is diagnosed and stays empty");
        {
            PadRig r;
            juce::String program = "root = Stack([g1, g2])\ng1 = PadGrid([";

            for (int n = 1; n <= 16; ++n)
                program << "p" << n << (n < 16 ? ", " : "])\n");

            program << "g2 = PadGrid([q1, q2])\nq1 = Pad(1)\nq2 = Pad(2)\n";

            for (int n = 1; n <= 16; ++n)
                program << "p" << n << " = Pad(" << n << ")\n";

            r.push (program);
            r.finish();
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 1, problemText (r.panel.runtime().actionErrors()));
            expect (r.pad ("q1")->getParentComponent() == nullptr && r.pad ("q2")->getParentComponent() == nullptr, "the second grid shows no pad");
            expect (r.pad ("p16")->getParentComponent() != nullptr, "the first grid keeps its pads");
            expectEquals (r.shownCounts.back(), 16, "the pad count is the first grid's");
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 1, "still once");
        }

        beginTest ("the second PadGrid takes over when the first goes away");
        {
            PadRig r;
            r.push ("root = Stack([g1, g2])\ng1 = PadGrid([a])\ng2 = PadGrid([q1, q2, q3])\na = Pad(1)\nq1 = Pad(1)\nq2 = Pad(2)\nq3 = Pad(3)\n");
            r.finish();
            expect (r.pad ("q1")->getParentComponent() == nullptr, "the second grid starts empty");
            expectEquals (r.shownCounts.back(), 1);

            r.push ("root = Stack([g2])\ng2 = PadGrid([q1, q2, q3])\nq1 = Pad(1)\nq2 = Pad(2)\nq3 = Pad(3)\n");   // the first grid is gone
            r.finish();
            fmPump();
            r.panel.flushForTesting();
            expect (r.pad ("q1")->getParentComponent() != nullptr && r.pad ("q3")->getParentComponent() != nullptr, "the second grid now shows its pads");
            expectEquals (r.shownCounts.back(), 3, "and reports its count");
            int ignored = 0;

            for (const auto& d : r.panel.runtime().actionErrors())
                if (d.message.contains ("second PadGrid"))
                    ++ignored;

            expect (ignored <= 1, "the old diagnostic is not repeated: " + problemText (r.panel.runtime().actionErrors()));
        }

        beginTest ("click posts note and velocity");
        {
            PadRig r;
            r.push ("root = PadGrid([a])\na = Pad(3)\n");
            r.finish();
            auto* p = r.pad ("a");
            const auto h = (float) p->getHeight();
            PadRig::mouse (*p, 0.0f, true);
            expectEquals ((int) r.posted.size(), 1);
            expectEquals (r.posted.back().note, 38, "pad 3 plays note 38");
            expectEquals (r.posted.back().velocity, 127, "the top edge is loudest");
            PadRig::mouse (*p, 0.0f, false);
            expectEquals (r.posted.back().velocity, 0, "release is a note off");
            expectEquals (r.posted.back().note, 38);
            PadRig::mouse (*p, h, true);
            expectEquals (r.posted.back().velocity, 1, "the bottom edge is softest");
            PadRig::mouse (*p, h * 0.5f, true);
            expectEquals (r.posted.back().velocity, 64, "the middle is half");
            PadRig::mouse (*p, h * 0.5f, false);
            expectEquals ((int) r.posted.size(), 5, "down, up, down, down, up");
        }

        beginTest ("note-off goes to the note that was started");
        {
            PadRig r;
            r.push ("root = PadGrid([a])\na = Pad(3)\n");
            r.finish();
            auto* p = r.pad ("a");
            PadRig::mouse (*p, 3.0f, true);
            r.panel.applyPatch ("a = Pad(4)\n");
            r.panel.flushForTesting();
            expectEquals (r.pad ("a")->number(), 4, "the pad was renumbered while held");
            PadRig::mouse (*r.pad ("a"), 3.0f, false);
            expectEquals (r.posted.back().note, 38, "the note-off is for the original note");
            expectEquals (r.posted.back().velocity, 0);
            expectEquals ((int) r.posted.size(), 2);
        }

        beginTest ("a pad destroyed while held posts its note-off");
        {
            PadRig r;
            auto pad = std::make_unique<Pad> (r.services);
            render::ComponentProps props;
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("pad", 3);
            props.props = juce::var (obj);
            pad->update (props, {});
            pad->setSize (50, 50);
            PadRig::mouse (*pad, 3.0f, true);
            expectEquals ((int) r.posted.size(), 1);
            pad.reset();
            expectEquals ((int) r.posted.size(), 2);
            expectEquals (r.posted.back().note, 38);
            expectEquals (r.posted.back().velocity, 0);
        }

        beginTest ("out-of-range numbers from the model are dropped");
        {
            PadRig r;
            r.push ("root = PadGrid([a, b, c, d])\na = Pad(4294967299)\nb = Pad(1e300)\nc = Pad(-3)\nd = Pad(2)\n");
            r.finish();
            expectEquals (r.pad ("a")->number(), 0, "4294967299 must not wrap to 3");
            expectEquals (r.pad ("b")->number(), 0);
            expectEquals (r.pad ("c")->number(), 0);
            expectEquals (r.pad ("d")->number(), 2);
            expectEquals (r.shownCounts.back(), 1);
            expectEquals ((int) r.panel.runtime().actionErrors().size(), 3, "one diagnostic per dropped pad: " + problemText (r.panel.runtime().actionErrors()));
        }

        beginTest ("label defaults to the sound name");
        {
            PadRig r;
            r.push ("root = PadGrid([a, b])\na = Pad(1)\nb = Pad(1, \"Boom\")\n");
            r.finish();
            expectEquals (r.pad ("a")->labelText(), juce::String ("Kick deep"));
            expectEquals (r.pad ("b")->labelText(), juce::String ("Boom"));
            expectEquals (audio::kitDisplayName ("kick_deep"), juce::String ("Kick deep"));
            expectEquals (audio::kitDisplayName ("snare"), juce::String ("Snare"));
        }

        beginTest ("activity lights the pad");
        {
            PadRig r;
            r.push ("root = PadGrid([a, b])\na = Pad(5)\nb = Pad(6)\n");
            r.finish();
            auto* p = r.pad ("a");
            expect (! p->isHeld());
            r.activity.set (5, true);
            expect (p->isHeld(), "pad 5 is held");
            expect (! r.pad ("b")->isHeld(), "pad 6 is not");
            r.activity.set (5, false);
            expect (p->isHeld(), "a quick tap stays lit for a moment");
            fmPump (200);
            expect (! p->isHeld(), "and goes out after 80 ms");
        }

        beginTest ("a click lights the pad for at least 80 ms");
        {
            PadRig r;
            r.push ("root = PadGrid([a])\na = Pad(2)\n");
            r.finish();
            auto* p = r.pad ("a");
            PadRig::mouse (*p, 3.0f, true);
            PadRig::mouse (*p, 3.0f, false);
            expect (p->isHeld(), "still lit right after a quick tap");
            fmPump (200);
            expect (! p->isHeld(), "out after the minimum time");
        }
    }
};

static PadTests padTests;
