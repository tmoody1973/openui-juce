#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;
using openui::audio::Keyboard;

namespace
{
    struct Posted { int note, velocity, channel; };

    struct KeyboardRig
    {
        KeyboardRig()
        {
            panel.setSize (912, 120);
            panel.setVisible (true);   // JUCE's key hit test (reallyContains) asks the top-level component which child is there, and an invisible one has none
        }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
            panel.flushForTesting();
        }

        Keyboard* keys()  { return dynamic_cast<Keyboard*> (panel.reconciler().find ("keys")); }

        /** A click on a key: what MidiKeyboardComponent::mouseDown and mouseUp do to the state, on the channel it was given.
            (Its mouse handling asks JUCE whether the point is inside the window, which a headless test has none of.) */
        void click (Keyboard& k, int note, float velocity)
        {
            const auto channel = k.keyboard().getMidiChannel();
            k.midiState().noteOn (channel, note, velocity);
            k.midiState().noteOff (channel, note, 0.0f);
        }

        std::vector<Posted> posted;
        audio::KeyboardServices services = [this] { audio::KeyboardServices s; s.post = [this] (int n, int v, int c) { posted.push_back ({ n, v, c }); }; return s; }();
        render::ComponentRegistry registry = [this] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerKeyboard (r, services); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };
}

struct KeyboardTests : juce::UnitTest
{
    KeyboardTests() : juce::UnitTest ("Keyboard", "audio") {}

    void runTest() override
    {
        beginTest ("keyboard on synth2 posts channel 3");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth2\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k == nullptr)
                return;

            expectEquals (k->channel(), 3);
            r.click (*k, Keyboard::lowestNote(), 0.8f);

            expectEquals ((int) r.posted.size(), 2, "a press and a release");

            if (r.posted.size() == 2)
            {
                expectEquals (r.posted[0].note, k->lowestNote());
                expectEquals (r.posted[0].channel, 3);
                expectEquals (r.posted[0].velocity, 102, "0.8 of 127");
                expectEquals (r.posted[1].note, k->lowestNote());
                expectEquals (r.posted[1].velocity, 0, "the release is a note-off");
                expectEquals (r.posted[1].channel, 3);
            }
        }

        beginTest ("each synth slot plays its own channel: synth1 2, synth2 3, synth3 4");
        {
            for (int slot = 1; slot <= 3; ++slot)
            {
                KeyboardRig r;
                r.load ("keys = Keyboard(\"synth" + juce::String (slot) + "\")\nroot = Stack([keys])\n");
                auto* k = r.keys();
                expect (k != nullptr, "mounted");

                if (k != nullptr)
                    expectEquals (k->channel(), slot + 1);
            }
        }

        beginTest ("keyboard for a device it does not know plays nothing");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"bogus\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k != nullptr)
            {
                expectEquals (k->channel(), 0);
                r.click (*k, Keyboard::lowestNote(), 0.8f);
                expect (r.posted.empty(), "nothing is posted");
            }
        }

        beginTest ("keyboard never touches the processor's MIDI: its state is never processed, so a played key stays pending in it");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth1\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k == nullptr)
                return;

            r.click (*k, Keyboard::lowestNote(), 0.8f);

            // Only processNextMidiBuffer (with injectIndirectEvents, the clicks) drains a MidiKeyboardState into a MIDI buffer. If the component (or anything it
            // starts) had called it, the press would be gone from here. The audio path gets notes only through the post service.
            juce::MidiBuffer buffer;
            k->midiState().processNextMidiBuffer (buffer, 0, 512, true);
            expectEquals (buffer.getNumEvents(), 2, "the press and release are still queued, untouched");
        }

        beginTest ("a key held when the Keyboard goes away is released: no hanging synth voice");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth2\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k == nullptr)
                return;

            k->midiState().noteOn (k->keyboard().getMidiChannel(), 40, 0.5f);
            expectEquals ((int) r.posted.size(), 1, "the press");
            r.panel.applyPatch ("root = Stack([])\n");   // a merge, reset or error takes the Keyboard off the panel
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            expect (r.keys() == nullptr, "the Keyboard is gone");
            expectEquals ((int) r.posted.size(), 2, "a note-off was posted");

            if (r.posted.size() == 2)
                expect (r.posted[1].note == 40 && r.posted[1].velocity == 0 && r.posted[1].channel == 3, "note 40 off on channel 3");
        }

        beginTest ("a key held when the Keyboard stops being a known device is released on its old channel");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth2\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k == nullptr)
                return;

            k->midiState().noteOn (k->keyboard().getMidiChannel(), 40, 0.5f);
            r.panel.applyPatch ("keys = Keyboard(\"bogus\")\n");
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            expectEquals (k->channel(), 0, "it is now disabled");
            expectEquals ((int) r.posted.size(), 2, "a note-off was posted");

            if (r.posted.size() == 2)
                expect (r.posted[1].note == 40 && r.posted[1].velocity == 0 && r.posted[1].channel == 3, "note 40 off on channel 3, not lost with the channel");

            // and a move to another synth releases on the old one
            r.posted.clear();
            r.panel.applyPatch ("keys = Keyboard(\"synth1\")\n");
            r.panel.flushForTesting();
            fmPump();
            k->midiState().noteOn (k->keyboard().getMidiChannel(), 41, 0.5f);
            r.panel.applyPatch ("keys = Keyboard(\"synth3\")\n");
            r.panel.flushForTesting();
            fmPump();
            expect (r.posted.size() == 2 && r.posted[1].note == 41 && r.posted[1].velocity == 0 && r.posted[1].channel == 2, "synth1's key goes off on channel 2 when the Keyboard is retargeted");
        }

        beginTest ("keyboard does not take keyboard focus and maps no computer keys, so Sixteen's pad keys keep working");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth1\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k == nullptr)
                return;

            expect (! k->keyboard().getWantsKeyboardFocus(), "no keyboard focus");
            expect (! k->getWantsKeyboardFocus(), "the wrapper neither");

            for (const auto c : juce::String ("asdfqwerzxcv1234wetyuo"))
                expect (! k->keyboard().keyPressed (juce::KeyPress (c, juce::ModifierKeys(), c)), juce::String::charToString (c) + " is not a note key");

            expectEquals ((int) r.posted.size(), 0);
        }

        beginTest ("keyboard fits the panel: two octaves, 14 white keys across the width");
        {
            KeyboardRig r;
            r.load ("keys = Keyboard(\"synth1\")\nroot = Stack([keys])\n");
            auto* k = r.keys();
            expect (k != nullptr, "mounted");

            if (k != nullptr)
            {
                expectEquals (k->getWidth(), 912);
                expectEquals (k->getHeight(), 96, "the mockup's 96 px");
                expectWithinAbsoluteError (k->keyboard().getKeyWidth() * 14.0f, 912.0f, 1.0f);
                logMessage ("keyboard " + k->getBounds().toString() + ", key width " + juce::String (k->keyboard().getKeyWidth()));
            }
        }
    }
};

static KeyboardTests keyboardTests;
