#include "../../apps/sixteen/AnalysisFeed.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

#include <cmath>

// Task 7: Sixteen's real processor through the parameter bridge (every parameter, both ways, CLAUDE.md section 7 row
// "Binding"), and the analysis feed that publishes the meter readings as read-only variables. Built as the effect so a
// reference sine can go in at the input; the parameter list is the same for both targets. No window is opened.
using namespace openui::formtest;

namespace
{
    // A settle wait under a ~12x sanitizer slowdown, not a pass tolerance: the pass condition (every parameter agrees both ways) is unchanged.
   #if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    constexpr int kSettleWaitMs = 600000;
   #elif defined(__has_feature)
    #if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
    constexpr int kSettleWaitMs = 600000;
    #else
    constexpr int kSettleWaitMs = 60000;
    #endif
   #else
    constexpr int kSettleWaitMs = 60000;
   #endif
}
using openui::audio::ParameterBridge;

namespace
{
    /** Destroyed in reverse: the bridge first, then the Panel, then the processor. */
    struct SixteenRig
    {
        juce::var state (const juce::String& id)  { return h.state ("$" + id); }

        void settle()
        {
            fmPump();
            h.panel.flushForTesting();
        }

        SixteenProcessor processor;
        FmHarness h;
        ParameterBridge bridge { processor, h.panel };
    };

    /** One parameter and the two values the test moves it to: `viaAction` through @Set, `viaHost` through the host. */
    struct Plan
    {
        juce::RangedAudioParameter* param = nullptr;
        juce::String id;
        float viaAction = 0.0f, viaHost = 0.0f;   // real units (choice: index)
        float tolerance = 0.0f;
    };

    float legal (const juce::RangedAudioParameter& p, double normalised)
    {
        const auto& r = p.getNormalisableRange();
        return r.snapToLegalValue (r.convertFrom0to1 ((float) normalised));
    }

    Plan planFor (juce::RangedAudioParameter& p)
    {
        Plan plan;
        plan.param = &p;
        plan.id = p.getParameterID();
        const auto& r = p.getNormalisableRange();
        const auto def = p.convertFrom0to1 (p.getDefaultValue());

        if (p.isBoolean() || p.isDiscrete())
        {
            // Bool and choice: a distinct index each time; the default is neither.
            const auto n = (int) std::lround (r.end - r.start) + 1;
            const auto d = (int) std::lround (def - r.start);
            plan.viaAction = r.start + (float) ((d + 1) % n);
            plan.viaHost = r.start + (float) ((d + 2) % n);
            plan.tolerance = 0.0f;
            return plan;
        }

        plan.tolerance = std::max (r.interval, 1.0e-6f * (r.end - r.start));
        plan.viaAction = legal (p, p.getDefaultValue() < 0.5f ? 0.75 : 0.25);
        plan.viaHost = legal (p, std::abs (plan.viaAction - legal (p, 0.4)) <= plan.tolerance ? 0.6 : 0.4);
        return plan;
    }

    juce::String literal (const Plan& plan)
    {
        auto* p = plan.param;

        if (p->isBoolean())
            return plan.viaAction > 0.5f ? "true" : "false";

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
            return "\"" + choice->choices[(int) std::lround (plan.viaAction)].replace ("\\", "\\\\").replace ("\"", "\\\"") + "\"";

        if (p->isDiscrete())
            return juce::String ((int) std::lround (plan.viaAction));

        return juce::String ((double) plan.viaAction, 9);
    }

    /** What the store must hold for `value` (real units): a bool, an exact choice text, an int or a number. */
    bool storeMatches (const Plan& plan, const juce::var& stored, float value)
    {
        auto* p = plan.param;

        if (p->isBoolean())
            return stored.isBool() && (bool) stored == (value > 0.5f);

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
            return stored.toString() == choice->choices[(int) std::lround (value)];

        return (stored.isInt() || stored.isInt64() || stored.isDouble()) && std::abs ((double) stored - (double) value) <= (double) plan.tolerance;
    }

    float realValue (const juce::RangedAudioParameter& p)
    {
        return p.convertFrom0to1 (p.getValue());
    }

    /** A 997 Hz sine at -6 dBFS peak (the reference signal G2, as the analysis rows use it), stereo, 48 kHz. */
    void renderSine (SixteenProcessor& p, double fs, int block, double seconds)
    {
        const auto amplitude = (float) std::pow (10.0, -6.0 / 20.0);
        const auto total = (int) std::lround (seconds * fs);
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);

            for (int i = 0; i < n; ++i)
            {
                const auto v = amplitude * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 997.0 * (double) (done + i) / fs);

                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, v);
            }

            auto view = juce::AudioBuffer<float> (buffer.getArrayOfWritePointers(), 2, n);
            p.processBlock (view, midi);
        }
    }
}

struct SixteenBindingTests final : juce::UnitTest
{
    SixteenBindingTests() : juce::UnitTest ("Sixteen binding", "Sixteen") {}

    void runTest() override
    {
        beginTest ("every parameter agrees both ways");
        {
            SixteenRig r;
            std::vector<Plan> plans;

            for (auto* p : r.processor.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                    plans.push_back (planFor (*ranged));

            expectEquals ((int) plans.size(), r.processor.getParameters().size(), "every parameter is a RangedAudioParameter");
            logMessage ("parameters tested: " + juce::String ((int) plans.size()));

            // A parameter whose ID is not a legal variable name is left unbound by the bridge; none may be.
            const auto boundNames = r.bridge.boundNames();
            expectEquals (boundNames.size(), (int) plans.size(), "every parameter ID is a legal variable name");

            for (const auto& plan : plans)
                expect (boundNames.contains ("$" + plan.id), plan.id + " is not bound");

            // Control to sound: one program with a Button per parameter, each running @Set on the parameter's ID.
            juce::StringArray lines, names;

            for (size_t i = 0; i < plans.size(); ++i)
            {
                names.add ("b" + juce::String ((int) i));
                lines.add (names[(int) i] + " = Button(\"B\", @Set($" + plans[i].id + ", " + literal (plans[i]) + "))");
            }

            r.h.load ("root = Stack([" + names.joinIntoString (", ") + "])\n" + lines.joinIntoString ("\n") + "\n");

            for (size_t i = 0; i < plans.size(); ++i)
                if (auto* b = fmFind<juce::Button> (r.h.at (names[(int) i])))
                    b->triggerClick();
                else
                    expect (false, "no button for " + plans[i].id);

            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto landed = fmWaitFor ([&]
            {
                return std::all_of (plans.begin(), plans.end(), [] (const Plan& p)
                                    { return std::abs (realValue (*p.param) - p.viaAction) <= p.tolerance; });
            }, kSettleWaitMs);
            logMessage ("@Set landed everywhere: " + juce::String (landed ? "yes" : "no") + " after "
                        + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms");
            r.settle();

            for (const auto& plan : plans)
            {
                expect (std::abs (realValue (*plan.param) - plan.viaAction) <= plan.tolerance,
                        plan.id + " from @Set: wanted " + juce::String (plan.viaAction) + ", got " + juce::String (realValue (*plan.param)));
                expect (storeMatches (plan, r.state (plan.id), realValue (*plan.param)),
                        plan.id + " store after @Set: " + r.state (plan.id).toString());
            }

            // Host to control: the host moves every parameter; the store follows on the message thread.
            const auto t1 = juce::Time::getMillisecondCounterHiRes();

            for (const auto& plan : plans)
                plan.param->setValueNotifyingHost (plan.param->convertTo0to1 (plan.viaHost));

            const auto followed = fmWaitFor ([&]
            {
                return std::all_of (plans.begin(), plans.end(), [&] (const Plan& p)
                                    { return storeMatches (p, r.state (p.id), p.viaHost); });
            }, kSettleWaitMs);
            logMessage ("host moves followed everywhere: " + juce::String (followed ? "yes" : "no") + " after "
                        + juce::String (juce::Time::getMillisecondCounterHiRes() - t1, 0) + " ms");
            r.settle();

            for (const auto& plan : plans)
                expect (storeMatches (plan, r.state (plan.id), plan.viaHost),
                        plan.id + " store after the host moved it to " + juce::String (plan.viaHost) + ": " + r.state (plan.id).toString());
        }

        beginTest ("analysis publishes");
        {
            SixteenRig r;
            constexpr double fs = 48000.0;
            constexpr int block = 512;
            r.processor.setRateAndBufferSizeDetails (fs, block);
            r.processor.prepareToPlay (fs, block);
            r.bridge.addReadOnly (sixteen::analysisNames());
            renderSine (r.processor, fs, block, 1.0);
            r.processor.drainAnalysisForTesting();

            auto& rt = r.h.panel.runtime();
            int evaluations = 0;
            const auto previous = rt.onChange;
            rt.onChange = [&] { ++evaluations; if (previous) previous(); };
            sixteen::publishAnalysis (r.bridge, r.processor.latestReadout());
            rt.onChange = previous;
            expectEquals (evaluations, 1, "nine changed readings, one evaluation (final review I1)");
            r.settle();

            const auto peak = r.h.state ("$meter_peak_l");
            logMessage ("$meter_peak_l = " + juce::String ((double) peak, 4));
            expectWithinAbsoluteError ((double) peak, -6.00, 0.01, "A1: -6.00 +- 0.01 dB");

            const auto spectrum = r.h.state ("$spectrum");
            expect (spectrum.isArray(), "$spectrum is an array");
            expectEquals (spectrum.size(), 64);

            for (int i = 0; i < spectrum.size(); ++i)
                expect (spectrum[i].isDouble() || spectrum[i].isInt(), "band " + juce::String (i) + " is a number");

            expectEquals (sixteen::analysisNames().size(), 9);

            for (const auto& name : sixteen::analysisNames())
                expect (! r.h.state ("$" + name).isVoid(), name + " is present");
        }
    }
};

static SixteenBindingTests sixteenBindingTests;
