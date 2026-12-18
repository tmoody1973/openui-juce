#pragma once

#include <openui_juce/openui_juce.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>

namespace openui::audio
{
    /** What a Waveform needs from the host: the bytes of a library sample by name (a WAV file), or an empty block for a name
        the host does not know. Called on the message thread. A null function shows nothing. */
    struct WaveformServices
    {
        std::function<juce::MemoryBlock (const juce::String& name)> sampleBytes;
    };

    /** `Waveform(name)`: the outline of one library sample (a name from list_samples), drawn with an AudioThumbnail in the
        theme's meter colour under the name as a tiny uppercase line. It only shows; nothing a person does changes it.
        Registered through the same API a third party would use (R11). */
    void registerWaveform (render::ComponentRegistry&, WaveformServices&);

    /** The waveform. Public so a host or test can ask what it shows. */
    class Waveform final : public render::RenderedComponent
    {
    public:
        explicit Waveform (WaveformServices&);

        /** The name now drawn, "" when the program gave none or the host did not know it. */
        juce::String sampleName() const  { return drawnName; }

        /** The drawn sample's length in seconds (the thumbnail's own); 0 when nothing is drawn. */
        double seconds() const  { return thumbnail.getTotalLength(); }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        void show (const juce::String& name);

        WaveformServices& services;
        juce::String requestedName, drawnName;
        juce::AudioFormatManager formats;
        juce::AudioThumbnailCache cache { 1 };
        juce::AudioThumbnail thumbnail { 512, formats, cache };
    };
}
