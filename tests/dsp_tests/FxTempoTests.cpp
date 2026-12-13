#include <dsp_core/dsp_core.h>

// Parked item 2c: a synced delay follows the sequencer clock's tempo (host or internal), block by block.
namespace
{
    constexpr double fxTempoFs = 48000.0;

    struct FxTempoRig
    {
        FxTempoRig()
        {
            refs = dspcore::addParameters (all);
            auto& fx = refs.fx[0];
            *fx.type = 2;                 // Delay
            *fx.p[1] = 0.0f;              // no feedback: one echo
            *fx.p[2] = 1.0f;              // damping off (20 kHz)
            *fx.p[3] = 0.5f;              // sync 1/8
            *fx.mix = 100.0f;             // wet only
            clock.prepare (fxTempoFs);
            slot = std::make_unique<dspcore::FxSlot> (fx);
            slot->followTempo (&clock);
            slot->prepare (fxTempoFs, 512);
        }

        /** Runs n samples (blocks of 512) with the host at `bpm`, an impulse at block-relative `impulse` (or none).
            Returns the left channel. */
        std::vector<float> run (int n, double bpm, int impulse = -1)
        {
            std::vector<float> y;

            for (int pos = 0; pos < n; pos += 512)
            {
                juce::AudioBuffer<float> audio (2, 512);
                audio.clear();

                if (impulse >= pos && impulse < pos + 512)
                    for (int ch = 0; ch < 2; ++ch)
                        audio.setSample (ch, impulse - pos, 1.0f);

                clock.setHost (ppq, bpm, true);
                clock.beginBlock (512);
                slot->process (audio, {});
                clock.endBlock();
                ppq += 512.0 * bpm / (60.0 * fxTempoFs);
                y.insert (y.end(), audio.getReadPointer (0), audio.getReadPointer (0) + 512);
            }

            return y;
        }

        static int loudest (const std::vector<float>& y)
        {
            return (int) std::distance (y.begin(), std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }));
        }

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        dspcore::ParamRefs refs;
        dspcore::Clock clock;
        std::unique_ptr<dspcore::FxSlot> slot;
        double ppq = 0.0;
    };
}

class FxTempoTests final : public juce::UnitTest
{
public:
    FxTempoTests() : juce::UnitTest ("Fx tempo", "dsp_core") {}

    void runTest() override
    {
        beginTest ("a synced delay (1/8) follows a host tempo change: 120 BPM -> 12000 samples, 100 BPM -> 14400");
        FxTempoRig rig;
        rig.run (2048, 120.0);                               // past the type crossfade, tempo settled
        const auto a = rig.run (24576, 120.0, 1024);
        expectEquals (FxTempoRig::loudest (a), 1024 + 12000);

        rig.run (48000, 100.0);                              // the 50 ms glide to the new time
        const auto b = rig.run (24576, 100.0, 1024);
        expectEquals (FxTempoRig::loudest (b), 1024 + 14400);
    }
};

static FxTempoTests fxTempoTests;
