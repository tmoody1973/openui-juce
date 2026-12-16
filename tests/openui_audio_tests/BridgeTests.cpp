#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"
#include "StubProcessor.h"

#include <thread>

using namespace openui::formtest;
using openui::audio::ParameterBridge;
using openui::audiotest::HostLog;
using openui::audiotest::StubProcessor;

namespace
{
    /** Destroyed in reverse: the bridge first (it unsets the Panel's bindings), then the Panel, then the processor. */
    struct Rig
    {
        Rig()   { processor.addListener (&log); }
        ~Rig()  { processor.removeListener (&log); }

        juce::var state (const juce::String& name)  { return h.state (name); }

        void click (const juce::String& statement)
        {
            if (auto* b = fmFind<juce::Button> (h.at (statement)))
                b->triggerClick();

            fmPump();
            h.panel.flushForTesting();
        }

        StubProcessor processor;
        HostLog log;
        FmHarness h;
        ParameterBridge bridge { processor, h.panel };
    };

    const char* const sliderProgram =
        "root = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cutoff\", {}, $cutoff)\n";

    juce::String diagnosticsText (const std::vector<openui::lang::Diagnostic>& ds)
    {
        juce::StringArray out;

        for (const auto& d : ds)
            out.add (d.code + ": " + d.message);

        return out.joinIntoString (" | ");
    }
}

struct BridgeTests : juce::UnitTest
{
    BridgeTests() : juce::UnitTest ("Parameter bridge", "audio") {}

    void runTest() override
    {
        beginTest ("both ways, every stub parameter");
        {
            Rig r;
            r.h.load ("root = Stack([c, o, m, w])\n"
                      "c = Button(\"C\", @Set($cutoff, 1200))\n"
                      "o = Button(\"O\", @Set($octave, 1))\n"
                      "m = Button(\"M\", @Set($mute, true))\n"
                      "w = Button(\"W\", @Set($wave, \"Square\"))\n");

            r.click ("c");
            expectWithinAbsoluteError (r.processor.cutoff->get(), 1200.0f, 0.1f, "cutoff from @Set");
            r.click ("o");
            expectEquals (r.processor.octave->get(), 1, "octave from @Set");
            r.click ("m");
            expect (r.processor.mute->get(), "mute from @Set");
            r.click ("w");
            expectEquals (r.processor.wave->getIndex(), 1, "wave from @Set");

            auto& p = r.processor;
            p.cutoff->setValueNotifyingHost (p.cutoff->convertTo0to1 (3000.0f));
            p.octave->setValueNotifyingHost (p.octave->convertTo0to1 (-2.0f));
            p.mute->setValueNotifyingHost (0.0f);
            p.wave->setValueNotifyingHost (p.wave->convertTo0to1 (0.0f));
            fmPump();

            expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) p.cutoff->get(), 1.0e-6, "cutoff to the store");
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 3000.0, 0.1);
            expect (r.state ("$octave").isInt(), "an int parameter stores an integer");
            expectEquals ((int) r.state ("$octave"), -2);
            expect (r.state ("$mute").isBool(), "a bool parameter stores a bool");
            expect (! (bool) r.state ("$mute"));
            expectEquals (r.state ("$wave").toString(), juce::String ("Saw"), "a choice stores its text");
        }

        beginTest ("choice text is matched and normalised");
        {
            Rig r;
            r.h.load ("root = Button(\"W\", @Set($wave, \"saw\"))\n");
            r.click ("root");
            expectEquals (r.processor.wave->getIndex(), 0);
            expectEquals (r.state ("$wave").toString(), juce::String ("Saw"));
        }

        beginTest ("wrong-kind writes are ignored");
        {
            Rig r;
            r.h.load ("root = Stack([c, w])\n"
                      "c = Button(\"C\", @Set($cutoff, \"loud\"))\n"
                      "w = Button(\"W\", @Set($wave, \"triangle\"))\n");
            r.log.clear();

            r.click ("c");
            expectEquals (r.processor.cutoff->get(), 1000.0f, "cutoff unchanged");
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 1000.0, 1.0e-6, "the store shows the parameter again");
            const auto& afterCutoff = r.h.panel.runtime().actionErrors();
            expectEquals ((int) afterCutoff.size(), 1, diagnosticsText (afterCutoff));

            if (afterCutoff.size() == 1)
            {
                expectEquals (afterCutoff[0].code, juce::String ("runtime-error"));
                expectEquals (afterCutoff[0].message, juce::String ("$cutoff takes a number, not \"loud\""));
            }

            r.click ("w");
            expectEquals (r.processor.wave->getIndex(), 2, "wave unchanged");
            expectEquals (r.state ("$wave").toString(), juce::String ("Sine"));
            const auto& afterWave = r.h.panel.runtime().actionErrors();
            expectEquals ((int) afterWave.size(), 1, diagnosticsText (afterWave));

            if (afterWave.size() == 1)
            {
                expectEquals (afterWave[0].code, juce::String ("runtime-error"));
                expectEquals (afterWave[0].message, juce::String ("$wave takes one of Saw, Square, Sine, not \"triangle\""));
            }

            expectEquals (r.log.changes.load(), 0, "no parameter moved");
            expectEquals (r.log.begins.load(), 0);
        }

        beginTest ("reset goes to the parameter default");
        {
            Rig r;
            r.h.load ("root = Stack([s, z])\n"
                      "s = Button(\"S\", @Set($cutoff, 5000))\n"
                      "z = Button(\"Z\", @Reset($cutoff))\n");
            r.click ("s");
            expectWithinAbsoluteError (r.processor.cutoff->get(), 5000.0f, 0.1f);
            r.log.clear();

            r.click ("z");
            const juce::RangedAudioParameter& cutoffParam = *r.processor.cutoff;   // getDefaultValue is private in AudioParameterFloat
            const auto def = cutoffParam.convertFrom0to1 (cutoffParam.getDefaultValue());
            expectWithinAbsoluteError (r.processor.cutoff->get(), def, 1.0e-3f);
            expectWithinAbsoluteError (r.processor.cutoff->get(), 1000.0f, 0.1f);
            expectEquals (r.log.begins.load(), 1, "one complete gesture");
            expectEquals (r.log.ends.load(), 1);
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) def, 1.0e-3, "the store mirrors it");
        }

        beginTest ("declared default does not move the sound");
        {
            Rig r;
            r.log.clear();
            r.h.load (juce::String ("$cutoff = 500\n") + sliderProgram);
            fmPump();
            expectEquals (r.processor.cutoff->get(), 1000.0f);
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 1000.0, 1.0e-6);
            expectEquals (r.log.changes.load(), 0);
            expectEquals (r.log.begins.load(), 0);

            if (auto* slider = fmFind<juce::Slider> (r.h.at ("root")))
                expectWithinAbsoluteError (slider->getValue(), 1000.0, 0.1, "the control shows the parameter");
            else
                expect (false, "no slider");
        }

        beginTest ("bound slider drag is one gesture");
        {
            Rig r;
            r.h.load (sliderProgram);
            auto* slider = fmFind<juce::Slider> (r.h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                r.log.clear();
                slider->onDragStart();
                slider->setValue (2000.0, juce::sendNotificationSync);
                slider->setValue (3000.0, juce::sendNotificationSync);
                slider->onDragEnd();
                fmPump();

                expectEquals (r.log.begins.load(), 1);
                expectEquals (r.log.ends.load(), 1);
                expect (r.log.changes.load() >= 1);
                expectWithinAbsoluteError (r.processor.cutoff->get(), 3000.0f, 0.1f);
                expectWithinAbsoluteError ((double) r.state ("$cutoff"), 3000.0, 0.1);
            }
        }

        beginTest ("two controls, one parameter");
        {
            Rig r;
            r.h.load ("root = Stack([a, b])\n"
                      "a = Slider(\"a\", \"continuous\", 20, 20000, 1, [1000], \"A\", {}, $cutoff)\n"
                      "b = Slider(\"b\", \"continuous\", 20, 20000, 1, [1000], \"B\", {}, $cutoff)\n");
            auto* first = fmFind<juce::Slider> (r.h.at ("a"));
            auto* second = fmFind<juce::Slider> (r.h.at ("b"));
            expect (first != nullptr && second != nullptr && first != second);

            if (first != nullptr && second != nullptr)
            {
                r.log.clear();
                first->onDragStart();

                for (auto v : { 2000.0, 3000.0, 4000.0 })
                {
                    first->setValue (v, juce::sendNotificationSync);
                    expectWithinAbsoluteError (second->getValue(), v, 0.1, "the second shows each new value");
                }

                first->onDragEnd();
                fmPump();
                r.h.panel.flushForTesting();
                expectEquals (r.log.begins.load(), 1, "exactly one begin");
                expectEquals (r.log.ends.load(), 1, "exactly one end");
                expectWithinAbsoluteError (second->getValue(), 4000.0, 0.1);
            }
        }

        beginTest ("host automation is not echoed");
        {
            Rig r;
            r.h.load (sliderProgram);
            r.log.clear();

            std::atomic<bool> done { false };
            std::thread automation ([&]
            {
                for (int i = 1; i <= 1000; ++i)
                    r.processor.cutoff->setValueNotifyingHost ((float) i / 1000.0f);

                done = true;
            });

            fmWaitFor ([&] { return done.load(); }, 30000);
            automation.join();
            fmPump();
            r.h.panel.flushForTesting();
            fmPump();

            expectEquals (r.log.begins.load(), 0, "no gesture");
            expectEquals (r.log.ends.load(), 0);
            expectEquals (r.log.changes.load(), 1000, "only the host's own changes");
            expectWithinAbsoluteError ((double) r.state ("$cutoff"), 20000.0, 1.0e-3, "the store ends at the last value");

            if (auto* slider = fmFind<juce::Slider> (r.h.at ("root")))
                expectWithinAbsoluteError (slider->getValue(), 20000.0, 0.1);
        }

        beginTest ("read-only publish");
        {
            Rig r;
            r.bridge.addReadOnly ({ "meter_peak_l" });
            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals ((double) r.state ("$meter_peak_l"), -6.0);

            r.h.load ("root = Button(\"Z\", @Set($meter_peak_l, 0))\n");
            r.click ("root");
            expectEquals ((double) r.state ("$meter_peak_l"), 0.0, "the program's write stands until the next publish");

            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals ((double) r.state ("$meter_peak_l"), -6.0, "the next publish restores it");

            auto& rt = r.h.panel.runtime();
            int changes = 0;
            auto previous = rt.onChange;
            rt.onChange = [&] { ++changes; if (previous) previous(); };

            r.bridge.publish ("meter_peak_l", -6.0);
            expectEquals (changes, 0, "an unchanged value marks nothing dirty");
            r.bridge.publish ("meter_peak_l", -3.0);
            expectEquals (changes, 1, "a changed value does");
            rt.onChange = previous;
        }

        beginTest ("bound names, kinds and current values");
        {
            Rig r;
            expectEquals (r.bridge.boundNames().joinIntoString (","), juce::String ("$cutoff,$mute,$octave,$wave"),
                          "gain-db is not a legal variable name");

            const auto cutoff = r.bridge.describe ("$cutoff");
            expect (cutoff.has_value() && cutoff->kind == openui::render::BoundValue::Kind::number);

            if (cutoff)
            {
                expectEquals (cutoff->range.start, 20.0);
                expectEquals (cutoff->range.end, 20000.0);
                expectWithinAbsoluteError (cutoff->range.interval, 0.1, 1.0e-6);
                expectWithinAbsoluteError (cutoff->range.convertFrom0to1 (0.5), 1000.0, 0.5, "the skew is the parameter's");
                expectWithinAbsoluteError ((double) cutoff->defaultValue, 1000.0, 1.0e-6);
                expect (cutoff->toText != nullptr);

                const juce::RangedAudioParameter& cutoffParam = *r.processor.cutoff;   // getText is private in AudioParameterFloat

                if (cutoff->toText)
                    expectEquals (cutoff->toText (1200.0), cutoffParam.getText (cutoffParam.convertTo0to1 (1200.0f), 0));
            }

            const auto octave = r.bridge.describe ("octave");   // a bare name, as a toggle item passes it
            expect (octave.has_value() && octave->kind == openui::render::BoundValue::Kind::number);

            if (octave)
            {
                expectEquals (octave->range.interval, 1.0, "an int parameter has interval 1");
                expect (octave->defaultValue.isInt());
            }

            const auto mute = r.bridge.describe ("mute");
            expect (mute.has_value() && mute->kind == openui::render::BoundValue::Kind::toggle);

            if (mute)
                expect (mute->defaultValue.isBool() && ! (bool) mute->defaultValue);

            const auto wave = r.bridge.describe ("$wave");
            expect (wave.has_value() && wave->kind == openui::render::BoundValue::Kind::choice);

            if (wave)
            {
                expectEquals (wave->choices.joinIntoString (","), juce::String ("Saw,Square,Sine"));
                expectEquals (wave->defaultValue.toString(), juce::String ("Sine"));
            }

            expect (! r.bridge.describe ("$gain-db").has_value());
            expect (! r.bridge.describe ("$nothing").has_value());
            expect (r.bridge.connect ("$nothing", nullptr) == nullptr);

            r.processor.octave->setValueNotifyingHost (r.processor.octave->convertTo0to1 (2.0f));
            auto waveLink = r.bridge.connect ("$wave", [] (const juce::var&) {});
            auto muteLink = r.bridge.connect ("mute", [] (const juce::var&) {});
            auto octaveLink = r.bridge.connect ("$octave", [] (const juce::var&) {});
            expect (waveLink != nullptr && muteLink != nullptr && octaveLink != nullptr, "connect never refuses a described name");

            if (waveLink != nullptr && muteLink != nullptr && octaveLink != nullptr)
            {
                expectEquals (waveLink->current().toString(), juce::String ("Sine"));
                expect (muteLink->current().isBool() && ! (bool) muteLink->current());
                expect (octaveLink->current().isInt());
                expectEquals ((int) octaveLink->current(), 2);
            }
        }

        beginTest ("a toggle item binds by its bare name");
        {
            Rig r;
            r.processor.mute->setValueNotifyingHost (1.0f);
            r.h.load ("$modes = {}\n"
                      "root = SwitchGroup(\"modes\", [SwitchItem(\"Mute\", \"\", \"mute\")], \"clear\", $modes)\n");
            auto* toggle = fmFind<juce::Button> (r.h.at ("root"));
            expect (toggle != nullptr);

            if (toggle != nullptr)
            {
                expect (toggle->getToggleState(), "shows the parameter at load");
                r.log.clear();
                r.click ("root");
                expect (! r.processor.mute->get(), "a click moves the parameter");
                expectEquals (r.log.begins.load(), 1, "as one complete gesture");
                expectEquals (r.log.ends.load(), 1);
                expect (! (bool) r.state ("$mute"));
            }
        }

        beginTest ("a complete, then a re-parse, still shows the new value");
        {
            Rig r;
            r.h.load (sliderProgram);
            auto* slider = fmFind<juce::Slider> (r.h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                r.log.clear();
                expect (slider->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
                const auto moved = r.processor.cutoff->get();
                expect (moved != 1000.0f, "the key moved the parameter");
                expectEquals (r.log.begins.load(), 1);

                r.h.patch ("root = Slider(\"c\", \"continuous\", 20, 20000, 1, [1000], \"Cut\", {}, $cutoff)\n");
                fmPump();
                auto* after = fmFind<juce::Slider> (r.h.at ("root"));
                expect (after == slider, "the control is kept");

                if (after != nullptr)
                    expectWithinAbsoluteError (after->getValue(), (double) moved, 1.0e-3, "the control shows the new value");

                expectWithinAbsoluteError ((double) r.state ("$cutoff"), (double) moved, 1.0e-3, "the store holds it");
            }
        }
    }
};

static BridgeTests bridgeTests;
