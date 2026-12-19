#include <dsp_core/dsp_core.h>

// Spec 3.3 parameter table: p1-p6 and mix default "per type". Controller ruling (task 12 fix round 1): the
// defaults are written only by Engine::setEffectType on the message thread; a change of fx{n}_type alone
// (host automation, a generic editor, a restore) leaves p1-p6 as they are.
namespace
{
    namespace fxmap = dspcore::fxmap;

    struct FxDefaultsRig
    {
        FxDefaultsRig()
        {
            juce::MessageManager::getInstance();   // this thread is the message thread (juce_MessageManager.h:300)
            refs = dspcore::addParameters (all);
            engine = std::make_unique<dspcore::Engine> (refs, false);
        }

        const dspcore::FxRefs& fx (int slot) const { return refs.fx[(size_t) slot]; }
        void setType (int slot, int type) { fx (slot).type->setValueNotifyingHost (fx (slot).type->convertTo0to1 ((float) type)); }

        /** 100 ms of message-thread time: timers and async updates get their chance to run. */
        static void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (100); }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        std::unique_ptr<dspcore::Engine> engine;
    };
}

class FxTypeDefaultsTests final : public juce::UnitTest
{
public:
    FxTypeDefaultsTests() : juce::UnitTest ("Fx type defaults", "dsp_core") {}

    void runTest() override
    {
        testTableMatchesSpec();
        testEqDefaultsMatchTheLayout();
        testSetEffectType();
        testTypeAloneKeepsValues();
        testRestoreKeepsSavedValues();
        testParamText();
    }

private:
    /** Decision 024: fx{n}_p1-p6 read in the slot's current type's units (spec 3.3.x), through the curve the engine uses. */
    void testParamText()
    {
        FxDefaultsRig rig;
        auto& p = rig.fx (0).p;
        // As a host asks: through AudioProcessorParameter, where getText and getValueForText are public.
        const auto param = [&p] (int i) -> juce::AudioProcessorParameter& { return *p[(size_t) i]; };
        const auto text = [&param] (int i, float v) { return param (i).getText (v, 0); };

        beginTest ("fx param text follows the type");
        {
            expectEquals (text (0, 0.5f), juce::String ("0 dB"), "EQ p1 at 0.5: the low shelf at 0 dB");
            expectEquals (text (0, 1.0f), juce::String ("+18.0 dB"));
            expectEquals (text (0, 0.0f), juce::String ("-18.0 dB"));
            expectEquals (text (1, 0.0f), juce::String ("20 Hz"), "EQ p2 runs 20 to 500 Hz");
            expectEquals (text (3, 1.0f), juce::String ("8 kHz"), "EQ p4 tops out at 8 kHz");

            rig.setType (0, 1);   // a compressor: the same values now read in its units
            const auto attack = text (2, 0.5f);
            expect (attack.endsWith (" ms"), "Compressor p3 is an attack time: " + attack);
            expectEquals (attack, juce::String (fxmap::logarithmic (0.5f, 0.1f, 100.0f), 1) + " ms", "on the engine's log curve (3.16 ms)");
            expectEquals (text (1, 0.5f), juce::String ("4.0:1"), "the ratio's mid is 4");
            expectEquals (text (0, 0.7f), juce::String ("-18.0 dB"), "threshold, linear -60 to 0 dB");

            rig.setType (0, 2);
            expectEquals (text (3, 0.5f), juce::String ("1/8"), "Delay p4 is the sync step");
            expectEquals (text (3, 0.0f), juce::String ("Free"));
            expectEquals (text (4, 1.0f), juce::String ("On"), "Delay p5 ping-pong");
            expectEquals (text (1, 1.0f), juce::String ("95%"), "Delay feedback tops out at 95 %");
        }

        beginTest ("unused fx param reads a dash");
        {
            const auto dash = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));   // spec 3.3: "the display shows '–'"
            rig.setType (0, 1);
            expectEquals (text (5, 0.3f), dash, "Compressor p6 does nothing");
            expectEquals (text (4, 0.3f), juce::String ("+7.2 dB"), "p5, make-up (0 to +24 dB), is used");
            rig.setType (0, 7);
            expectEquals (text (2, 0.3f), dash, "the limiter uses two settings");
            rig.setType (0, 20);
            expectEquals (text (0, 0.3f), dash, "a type with no kind uses none");

            for (int type = 0; type < 8; ++type)
                for (int i = 0; i < dspcore::numFxParams; ++i)
                    expect (dspcore::fxSettingName (type, i).isEmpty() == (i >= dspcore::fxUsedSettings (type)),
                            "used settings come first: type " + juce::String (type) + " p" + juce::String (i + 1));
        }

        beginTest ("fx param text round-trips");
        {
            for (int type = 0; type < 8; ++type)
            {
                rig.setType (0, type);

                for (int i = 0; i < dspcore::fxUsedSettings (type); ++i)
                    for (const auto v : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
                    {
                        const auto shown = text (i, v);
                        const auto back = param (i).getValueForText (shown);
                        expectEquals (text (i, back), shown, "type " + juce::String (type) + " p" + juce::String (i + 1) + " at " + juce::String (v));
                    }
            }

            rig.setType (0, 0);
            expectWithinAbsoluteError (param (0).getValueForText ("+2.0 dB"), (2.0f + 18.0f) / 36.0f, 1.0e-6f, "text to value on the EQ gain's linear curve");
            expectWithinAbsoluteError (param (3).getValueForText ("1.2 kHz"), (float) (std::log (1200.0 / 200.0) / std::log (40.0)), 1.0e-5f, "and on a log curve");
        }
    }

    void expectSlotHolds (const dspcore::FxRefs& fx, int type)
    {
        const auto d = dspcore::fxDefaultsFor (type);
        expect (d.has_value(), "kind " + juce::String (type));

        if (! d.has_value())
            return;

        for (int i = 0; i < dspcore::numFxParams; ++i)
            expectWithinAbsoluteError (fx.p[(size_t) i]->get(), d->p[(size_t) i], 1.0e-6f, "p" + juce::String (i + 1));

        expectWithinAbsoluteError (fx.mix->get(), d->mix, 1.0e-4f, "mix");
    }

    void testTableMatchesSpec()
    {
        beginTest ("per-type defaults map to the spec's Default columns (3.3.1-3.3.8)");
        const auto d = [] (int t) { return *dspcore::fxDefaultsFor (t); };
        const auto near = [this] (double got, double want, const char* what) { expectWithinAbsoluteError (got, want, std::abs (want) * 1.0e-4 + 1.0e-5, what); };

        near (fxmap::logarithmic (d (0).p[1], 20.0f, 500.0f), 120.0, "EQ low freq");
        near (fxmap::logarithmic (d (0).p[3], 200.0f, 8000.0f), 1000.0, "EQ mid freq");
        near (fxmap::logarithmic (d (0).p[5], 2000.0f, 18000.0f), 8000.0, "EQ high freq");
        near (fxmap::linear (d (1).p[0], -60.0f, 0.0f), -18.0, "comp threshold");
        near (fxmap::skewedMid (d (1).p[1], 1.0f, 20.0f, 4.0f), 4.0, "comp ratio");
        near (fxmap::logarithmic (d (1).p[2], 0.1f, 100.0f), 10.0, "comp attack");
        near (fxmap::logarithmic (d (1).p[3], 10.0f, 1000.0f), 100.0, "comp release");
        near (fxmap::logarithmic (d (2).p[0], 1.0f, 2000.0f), 375.0, "delay time");
        near (fxmap::linear (d (2).p[1], 0.0f, 95.0f), 35.0, "delay feedback");
        near (fxmap::logarithmic (d (2).p[2], 1000.0f, 20000.0f), 8000.0, "delay damping");
        expectEquals (fxmap::steps5 (d (2).p[3]), 2, "delay sync 1/8");
        expect (d (2).p[4] < 0.5f, "ping-pong off");
        near (d (3).p[0], 0.5, "reverb size"); near (d (3).p[1], 0.5, "reverb damping"); near (d (3).p[2], 1.0, "reverb width");
        near (fxmap::logarithmic (d (4).p[0], 0.01f, 10.0f), 1.0, "chorus rate");
        near (d (4).p[1], 0.25, "chorus depth");
        near (fxmap::linear (d (4).p[2], 1.0f, 30.0f), 7.0, "chorus centre");
        near (fxmap::linear (d (4).p[3], -0.95f, 0.95f), 0.0, "chorus feedback");
        near (fxmap::logarithmic (d (5).p[0], 0.01f, 10.0f), 0.5, "phaser rate");
        near (fxmap::logarithmic (d (5).p[2], 100.0f, 5000.0f), 1000.0, "phaser centre");
        near (fxmap::linear (d (5).p[3], -0.95f, 0.95f), 0.3, "phaser feedback");
        near (fxmap::linear (d (6).p[0], 0.0f, 36.0f), 12.0, "drive");
        near (fxmap::logarithmic (d (6).p[1], 1000.0f, 20000.0f), 12000.0, "drive tone");
        near (fxmap::linear (d (6).p[2], -24.0f, 6.0f), -6.0, "drive trim");
        near (fxmap::linear (d (7).p[0], -24.0f, 0.0f), -6.0, "limiter threshold");
        near (fxmap::logarithmic (d (7).p[1], 1.0f, 1000.0f), 100.0, "limiter release");

        const float mixes[] = { 100.0f, 100.0f, 30.0f, 25.0f, 50.0f, 50.0f, 100.0f, 100.0f };

        for (int t = 0; t < 8; ++t)
            expectEquals (d (t).mix, mixes[t]);

        expect (! dspcore::fxDefaultsFor (8).has_value() && ! dspcore::fxDefaultsFor (-1).has_value(), "no kind, no defaults");
    }

    void testEqDefaultsMatchTheLayout()
    {
        beginTest ("a fresh slot (EQ) already holds the EQ defaults");
        FxDefaultsRig rig;
        expectSlotHolds (rig.fx (0), 0);
    }

    void testSetEffectType()
    {
        beginTest ("setEffectType EQ -> Delay: the type, p1-p6 and mix take the Delay defaults together");
        FxDefaultsRig rig;
        rig.fx (3).p[0]->setValueNotifyingHost (0.9f);
        expect (rig.engine->setEffectType (3, 2));
        expectEquals (rig.fx (3).type->get(), 2);
        expectSlotHolds (rig.fx (3), 2);
        expectSlotHolds (rig.fx (0), 0);   // other slots untouched

        expect (! rig.engine->setEffectType (3, 9), "a value with no kind is refused");
        expect (! rig.engine->setEffectType (8, 2), "no slot 9");
        expectEquals (rig.fx (3).type->get(), 2);
        expectSlotHolds (rig.fx (3), 2);
    }

    void testTypeAloneKeepsValues()
    {
        beginTest ("a plain change of fx1_type with p-values set in the same block leaves them, after 100 ms");
        FxDefaultsRig rig;
        rig.fx (0).p[0]->setValueNotifyingHost (0.9f);
        rig.fx (0).p[1]->setValueNotifyingHost (0.2f);
        rig.setType (0, 2);   // what host automation or a generic editor does
        FxDefaultsRig::pump();
        expectEquals (rig.fx (0).type->get(), 2);
        expectWithinAbsoluteError (rig.fx (0).p[0]->get(), 0.9f, 1.0e-6f);
        expectWithinAbsoluteError (rig.fx (0).p[1]->get(), 0.2f, 1.0e-6f);
    }

    void testRestoreKeepsSavedValues()
    {
        beginTest ("a restore (p-values, then the type, then the rack) keeps the saved p-values");
        FxDefaultsRig rig;
        rig.fx (2).p[1]->setValueNotifyingHost (0.8f);   // replaceState writes parameters in its own order
        rig.setType (2, 4);
        rig.engine->restoreState (rig.engine->saveState());
        FxDefaultsRig::pump();
        expectEquals (rig.fx (2).type->get(), 4);
        expectWithinAbsoluteError (rig.fx (2).p[1]->get(), 0.8f, 1.0e-6f);
    }
};

static FxTypeDefaultsTests fxTypeDefaultsTests;
