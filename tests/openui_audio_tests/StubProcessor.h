#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

// A processor with one parameter of each kind the bridge maps (Task 6 brief), plus one whose ID is not a legal variable
// name, so the bridge must leave it unbound. No audio: processBlock is never called.
namespace openui::audiotest
{
    inline juce::NormalisableRange<float> cutoffRange()
    {
        juce::NormalisableRange<float> range (20.0f, 20000.0f, 0.1f);
        range.setSkewForCentre (1000.0f);
        return range;
    }

    struct StubProcessor final : juce::AudioProcessor
    {
        StubProcessor()
        {
            addParameter (cutoff = new juce::AudioParameterFloat (juce::ParameterID { "cutoff", 1 }, "Cutoff", cutoffRange(), 1000.0f));
            addParameter (octave = new juce::AudioParameterInt (juce::ParameterID { "octave", 1 }, "Octave", -2, 2, 0));
            addParameter (mute = new juce::AudioParameterBool (juce::ParameterID { "mute", 1 }, "Mute", false));
            addParameter (wave = new juce::AudioParameterChoice (juce::ParameterID { "wave", 1 }, "Wave",
                                                                 juce::StringArray { "Saw", "Square", "Sine" }, 2));
            addParameter (new juce::AudioParameterFloat (juce::ParameterID { "gain-db", 1 }, "Gain", -60.0f, 0.0f, 0.0f));
            addParameter (mix = new juce::AudioParameterFloat (juce::ParameterID { "mix", 1 }, "Mix", 0.0f, 1.0f, 1.0f));   // 0.5 is typeable
        }

        const juce::String getName() const override                    { return "Stub"; }
        void prepareToPlay (double, int) override                      {}
        void releaseResources() override                               {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override                   { return 0.0; }
        bool acceptsMidi() const override                              { return false; }
        bool producesMidi() const override                             { return false; }
        juce::AudioProcessorEditor* createEditor() override            { return nullptr; }
        bool hasEditor() const override                                { return false; }
        int getNumPrograms() override                                  { return 1; }
        int getCurrentProgram() override                               { return 0; }
        void setCurrentProgram (int) override                          {}
        const juce::String getProgramName (int) override               { return {}; }
        void changeProgramName (int, const juce::String&) override     {}
        void getStateInformation (juce::MemoryBlock&) override         {}
        void setStateInformation (const void*, int) override           {}

        juce::AudioParameterFloat* cutoff = nullptr;
        juce::AudioParameterInt* octave = nullptr;
        juce::AudioParameterBool* mute = nullptr;
        juce::AudioParameterChoice* wave = nullptr;
        juce::AudioParameterFloat* mix = nullptr;
    };

    /** What a host sees: gestures and value changes, counted from any thread. */
    struct HostLog final : juce::AudioProcessorListener
    {
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override       { ++changes; }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override       {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override    { ++begins; }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override      { ++ends; }

        void clear()  { begins = 0; ends = 0; changes = 0; }

        std::atomic<int> begins { 0 }, ends { 0 }, changes { 0 };
    };
}
