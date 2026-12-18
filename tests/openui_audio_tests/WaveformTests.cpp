#include <openui_audio/openui_audio.h>

#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

namespace
{
    /** A real factory sound's bytes by manifest name (kit/ or loops/), read from the repository's samples/factory. */
    juce::MemoryBlock factoryBytes (const juce::String& name)
    {
        const auto root = juce::File (OPENUI_FACTORY_SAMPLES_DIR);
        auto file = root.getChildFile (name.startsWith ("loop_") ? "loops" : "kit").getChildFile (name + ".wav");
        juce::MemoryBlock bytes;
        file.loadFileAsData (bytes);
        return bytes;
    }

    struct WaveformRig
    {
        WaveformRig()
        {
            panel.setSize (420, 120);
        }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
            fmPump();
        }

        audio::Waveform* wave()  { return dynamic_cast<audio::Waveform*> (panel.reconciler().find ("root")); }

        audio::WaveformServices services = [] { audio::WaveformServices s; s.sampleBytes = factoryBytes; return s; }();
        render::ComponentRegistry registry = [this] { render::ComponentRegistry r; render::registerStandardComponents (r); audio::registerWaveform (r, services); return r; }();
        FmTools tools;
        render::Panel panel { registry, {}, tools };
    };
}

struct WaveformTests : juce::UnitTest
{
    WaveformTests() : juce::UnitTest ("Waveform", "audio") {}

    void runTest() override
    {
        beginTest ("waveform draws the named sample");
        {
            WaveformRig r;
            r.load ("root = Waveform(\"loop_straight_120\")\n");
            auto* w = r.wave();
            expect (w != nullptr, "root is a Waveform");

            if (w == nullptr)
                return;

            expectEquals (w->sampleName(), juce::String ("loop_straight_120"));
            expect (w->seconds() > 1.0, "a loop is longer than a second");

            const auto bytes = factoryBytes ("loop_straight_120");
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (new juce::MemoryInputStream (bytes, false), true));
            expect (reader != nullptr, "the factory file reads");

            if (reader != nullptr)
                expectWithinAbsoluteError (w->seconds(), (double) reader->lengthInSamples / reader->sampleRate, 0.001);

            // A new name in the same statement redraws the same component.
            r.load ("root = Waveform(\"kick_deep\")\n");
            expect (r.wave() == w, "updated in place");
            expectEquals (w->sampleName(), juce::String ("kick_deep"));
            expectWithinAbsoluteError (w->seconds(), 0.65, 0.01);
        }

        beginTest ("waveform with an unknown name draws nothing and does not throw");
        {
            WaveformRig r;
            r.load ("root = Waveform(\"no_such_sound\")\n");
            auto* w = r.wave();
            expect (w != nullptr);

            if (w != nullptr)
                expectEquals (w->seconds(), 0.0);
        }
    }
};

static WaveformTests waveformTests;
