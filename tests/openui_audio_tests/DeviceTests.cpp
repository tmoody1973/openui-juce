#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

#include <tuple>

using namespace openui;
using namespace openui::formtest;

namespace
{
    struct Call { juce::String kind; int slot; bool on; };

    /** The first button inside `c` whose text is `text`. */
    juce::Button* buttonIn (juce::Component* c, const juce::String& text)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == text)
            return b;

        for (auto* child : c->getChildren())
            if (auto* found = buttonIn (child, text))
                return found;

        return nullptr;
    }

    struct DeviceRig
    {
        DeviceRig()  { panel.setSize (420, 320); }

        void push (const juce::String& text)  { panel.push (text); panel.flushForTesting(); }

        void finish()
        {
            panel.end();
            panel.flushForTesting();
            fmPump();
            panel.flushForTesting();
        }

        void load (const juce::String& program)  { push (program); finish(); }

        audio::Device* device (const juce::String& statement)  { return dynamic_cast<audio::Device*> (panel.reconciler().find (statement)); }

        int ons() const  { return (int) std::count_if (calls.begin(), calls.end(), [] (const Call& c) { return c.on; }); }
        int offs() const  { return (int) calls.size() - ons(); }

        juce::String problems()
        {
            juce::StringArray out;

            for (const auto& d : panel.runtime().actionErrors())
                out.add (d.code + ": " + d.message);

            return out.joinIntoString (" | ");
        }

        std::vector<Call> calls;
        std::vector<std::pair<int, juce::String>> types;
        struct Applied { juce::String kind; int slot; juce::var settings; };
        std::vector<Applied> applied;
        juce::StringArray refuse;   // keys the fake host does not take
        audio::DeviceServices services = [this]
        {
            audio::DeviceServices s;
            s.setActive = [this] (juce::String kind, int slot, bool on) { calls.push_back ({ kind, slot, on }); };
            s.setEffectType = [this] (int slot, juce::String type) { types.emplace_back (slot, type); return type != "Nonsense"; };
            s.applyStartingSettings = [this] (juce::String kind, int slot, const juce::var& settings)
            {
                applied.push_back ({ kind, slot, settings });
                return refuse;
            };
            s.position = [] (juce::String kind, int slot) { return kind == "synth" ? 2 + slot : 1; };
            return s;
        }();
        render::ComponentRegistry registry = [this]
        {
            render::ComponentRegistry r;
            render::registerStandardComponents (r);
            audio::registerDevice (r, services);
            return r;
        }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };
}

struct DeviceTests : juce::UnitTest
{
    DeviceTests() : juce::UnitTest ("Device", "audio") {}

    void runTest() override
    {
        beginTest ("device switches its slot on when the stream ends");
        {
            DeviceRig r;
            r.push ("root = Stack([bass])\nbass = Device(\"synth\", 2, [])\n");
            expectEquals ((int) r.calls.size(), 0, "still streaming: nothing yet");
            r.finish();
            expectEquals ((int) r.calls.size(), 1, r.problems());

            if (! r.calls.empty())
                expect (r.calls[0].kind == "synth" && r.calls[0].slot == 2 && r.calls[0].on, "synth 2 on");

            r.panel.applyPatch ("bass = Device(\"synth\", 2, [], \"\", \"Bass\")\n");
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.calls.size(), 1, "an edit that keeps the slot does not switch it again");
            expect (r.device ("bass") != nullptr && r.device ("bass")->isOn() && r.device ("bass")->displayName() == "Bass", "named in place");
            expectEquals (r.device ("bass")->shownPosition(), 4, "the header shows the host's position");
        }

        beginTest ("starting settings reach the host once, just before the slot switches on, and a refused key is one diagnostic");
        {
            DeviceRig r;
            r.refuse = { "bogus" };
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [], null, \"Bass\", {attack: 800, bogus: 1})\n");
            expectEquals ((int) r.applied.size(), 1, "asked once");

            if (! r.applied.empty())
            {
                expect (r.applied[0].kind == "synth" && r.applied[0].slot == 2, "for synth 2");
                expectEquals ((double) r.applied[0].settings["attack"], 800.0);
                expect (r.applied[0].settings.hasProperty ("bogus"), "the host sees every key and judges them");
            }

            expectEquals ((int) r.calls.size(), 1, "and the slot went on");
            expect (r.problems().contains ("bogus"), "the refused key is reported: " + r.problems());

            r.panel.applyPatch ("bass = Device(\"synth\", 2, [], null, \"Bass\", {attack: 900, bogus: 1})\n");
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.applied.size(), 1, "an edit of a placed Device asks the host nothing");

            r.panel.applyPatch ("root = Stack([])\n");
            r.panel.flushForTesting();
            fmPump();
            r.panel.applyPatch ("root = Stack([bass])\nbass = Device(\"synth\", 2, [], null, \"Bass\", {attack: 800, bogus: 1})\n");
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            expectEquals ((int) r.applied.size(), 2, "a remounted Device asks again: whether it is a first placement is the host's to know");
        }

        beginTest ("a Device with no settings asks the host nothing");
        {
            DeviceRig r;
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [])\n");
            expectEquals ((int) r.applied.size(), 0);
        }

        beginTest ("half-written Device does nothing");
        {
            DeviceRig r;
            r.push ("root = Stack([bass])\nbass = Device(\"syn");
            r.finish();
            expectEquals ((int) r.calls.size(), 0);
        }

        beginTest ("unmount switches the slot off");
        {
            DeviceRig r;
            r.load ("root = Stack([bass])\nbass = Device(\"effect\", 5, [], \"Delay\")\n");
            expectEquals (r.ons(), 1);
            r.panel.applyPatch ("root = Stack([])\n");
            r.panel.flushForTesting();
            fmPump();
            expectEquals (r.offs(), 1, "the slot went off");

            if (r.calls.size() == 2)
                expect (r.calls[1].kind == "effect" && r.calls[1].slot == 5 && ! r.calls[1].on, "effect 5 off");
        }

        beginTest ("duplicate slot keeps the first");
        {
            DeviceRig r;
            r.load ("root = Stack([a, b])\na = Device(\"synth\", 2, [])\nb = Device(\"synth\", 2, [])\n");
            expectEquals (r.ons(), 1, "one switch-on");
            expect (r.device ("a")->isOn() && ! r.device ("b")->isOn(), "the first holds the slot");
            expect (r.problems().contains ("written twice"), r.problems());

            r.panel.applyPatch ("root = Stack([b])\n");   // the first goes away: the second takes the slot over
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            fmPump();
            expectEquals (r.ons(), 2, "switched off then on for the second");
            expect (r.device ("b") != nullptr && r.device ("b")->isOn(), "the second now holds it");
        }

        beginTest ("a Device that is not holding a slot never blocks the one that is, whichever is older");
        {
            DeviceRig r;
            r.load ("root = Stack([a, b])\na = Device(\"synth\", 5, [])\nb = Device(\"synth\", 2, [])\n");   // a is dropped; b holds synth 2
            expectEquals (r.ons(), 1, "b took the slot");
            expect (r.device ("b") != nullptr && r.device ("b")->isOn(), "b holds synth 2");
            r.panel.applyPatch ("a = Device(\"synth\", 2, [])\n");   // the older one is corrected later: it must not take the slot
            r.panel.flushForTesting();
            fmPump();
            r.panel.flushForTesting();
            fmPump();
            expectEquals (r.ons(), 1, "the slot is not taken twice: " + r.problems());
            expect (r.device ("b")->isOn() && ! r.device ("a")->isOn(), "b still holds it");
            expect (r.problems().contains ("written twice"), r.problems());
        }

        beginTest ("slot out of range is dropped");
        {
            for (const auto* program : { "root = Stack([a])\na = Device(\"synth\", 4, [])\n",
                                         "root = Stack([a])\na = Device(\"synth\", 0, [])\n",
                                         "root = Stack([a])\na = Device(\"effect\", 9, [])\n",
                                         "root = Stack([a])\na = Device(\"pads\", 2, [])\n" })
            {
                DeviceRig r;
                r.load (program);
                expectEquals ((int) r.calls.size(), 0, juce::String (program));
                expect (r.problems().contains ("Device"), juce::String (program) + " -> [" + r.problems() + "]");
            }
        }

        beginTest ("a fractional slot is dropped");
        {
            DeviceRig r;
            r.load ("root = Stack([a])\na = Device(\"synth\", 1.5, [])\n");   // the schema says integer: the renderer drops it
            expectEquals ((int) r.calls.size(), 0);
        }

        beginTest ("effect device sets its type through setEffectType");
        {
            DeviceRig r;
            r.load ("root = Stack([fx])\nfx = Device(\"effect\", 3, [], \"Delay\")\n");
            expectEquals ((int) r.types.size(), 1);

            if (! r.types.empty())
                expect (r.types[0].first == 3 && r.types[0].second == "Delay", "delay on effect 3");

            r.panel.applyPatch ("fx = Device(\"effect\", 3, [], \"Reverb\")\n");
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.types.size(), 2, "a new type argument sets the type again");
            expectEquals (r.ons(), 1, "and the slot is not switched again");

            r.panel.applyPatch ("fx = Device(\"effect\", 3, [], \"Reverb\", \"Space\")\n");
            r.panel.flushForTesting();
            fmPump();
            expectEquals ((int) r.types.size(), 2, "the same type is not set twice");

            DeviceRig bad;
            bad.load ("root = Stack([fx])\nfx = Device(\"effect\", 1, [], \"Delay\")\n");
            bad.types.clear();
            bad.panel.applyPatch ("fx = Device(\"effect\", 1, [], \"Reverb\")\n");
            bad.panel.flushForTesting();
            fmPump();
            expectEquals ((int) bad.types.size(), 1);
        }

        beginTest ("a removed device stays off even though its statement is in the program");
        {
            DeviceRig r;
            r.services.removed = [] (juce::String kind, int slot) { return kind == "synth" && slot == 2; };
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [])\n");
            expectEquals (r.ons(), 0, "never switched on");
        }

        beginTest ("header buttons move and remove through the host");
        {
            DeviceRig r;
            std::vector<std::tuple<juce::String, int, int>> moves;
            std::vector<std::pair<juce::String, int>> removes;
            r.services.move = [&moves] (juce::String kind, int slot, int position) { moves.emplace_back (kind, slot, position); };
            r.services.remove = [&removes] (juce::String kind, int slot) { removes.emplace_back (kind, slot); };
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [])\n");   // the fake host puts synth 2 at 4

            for (const auto* key : { "Up", "Down", "Remove" })
            {
                auto* button = buttonIn (r.device ("bass"), key);
                expect (button != nullptr && button->isVisible(), juce::String ("the header has ") + key);

                if (button != nullptr)
                    button->triggerClick();

                fmPump();
            }

            expectEquals ((int) moves.size(), 2);

            if (moves.size() == 2)
            {
                expect (moves[0] == std::make_tuple (juce::String ("synth"), 2, 3), "up: one place earlier");
                expect (moves[1] == std::make_tuple (juce::String ("synth"), 2, 5), "down: one place later");
            }

            expect (removes.size() == 1 && removes[0] == std::make_pair (juce::String ("synth"), 2), "remove asks the host");
            expect (buttonIn (r.device ("bass"), "Bypass") == nullptr || ! buttonIn (r.device ("bass"), "Bypass")->isVisible(),
                    "no host values to bind: no bypass switch");
        }

        beginTest ("change key prefills without sending");
        {
            DeviceRig r;
            juce::StringArray prefills;
            int moves = 0, removes = 0;
            r.services.prefill = [&prefills] (juce::String text) { prefills.add (text); };
            r.services.move = [&moves] (juce::String, int, int) { ++moves; };
            r.services.remove = [&removes] (juce::String, int) { ++removes; };
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [], \"EQ\", \"Bass synth\")\n");
            const auto callsBefore = r.calls.size();

            auto* change = buttonIn (r.device ("bass"), "Change");
            auto* up = buttonIn (r.device ("bass"), "Up");
            expect (change != nullptr && change->isVisible(), "the header has a Change key");
            expect (change != nullptr && up != nullptr && change->getRight() <= up->getX(), "before move and remove");

            if (change != nullptr)
                change->triggerClick();

            fmPump();
            expectEquals (prefills.joinIntoString ("|"), juce::String ("Change the Bass synth: "));
            expect (moves == 0 && removes == 0 && r.calls.size() == callsBefore, "nothing else asked of the host");
        }

        beginTest ("a removed device shows collapsed until its statement leaves");
        {
            DeviceRig r;
            bool removed = false;
            r.services.removed = [&removed] (juce::String kind, int slot) { return removed && kind == "synth" && slot == 2; };
            r.load ("root = Stack([bass])\nbass = Device(\"synth\", 2, [body])\nbody = Stack([Button(\"Inside\")])\n");
            auto* device = r.device ("bass");
            const auto full = device->getPreferredHeight (400);
            expect (! device->isCollapsed() && buttonIn (device, "Inside")->isVisible(), "open while on the rack");

            removed = true;   // its header's remove button took it off
            expect (fmWaitFor ([device] { return device->isCollapsed(); }, 2000), "collapsed once the host says it is removed");
            const auto shownIn = [device] (juce::Component* c)   // visible up to the Device (no window here, so not isShowing)
            {
                for (; c != nullptr && c != device; c = c->getParentComponent())
                    if (! c->isVisible())
                        return false;

                return c == device;
            };
            expect (! shownIn (buttonIn (device, "Inside")) && ! shownIn (buttonIn (device, "Remove")), "the body and the keys are hidden");
            expectLessThan (device->getPreferredHeight (400), full, "only the header is left");

            r.panel.applyPatch ("root = Stack([])\n");   // the statement leaves: the slot is let go, so the host can forget the mark
            r.panel.flushForTesting();
            fmPump();
            expect (! r.calls.empty() && ! r.calls.back().on, "switched off as it left");
        }
    }
};

static DeviceTests deviceTests;
