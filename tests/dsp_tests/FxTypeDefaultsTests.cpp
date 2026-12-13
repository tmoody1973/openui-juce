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
    }

private:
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
