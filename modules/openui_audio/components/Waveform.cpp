// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont`.
namespace openui::audio
{
    namespace
    {
        constexpr int waveLabelHeightPx = 12, waveLabelGapPx = 6, waveHeightPx = 48, wavePreferredWidthPx = 240;
    }

    Waveform::Waveform (WaveformServices& s) : services (s)
    {
        formats.registerFormat (new juce::WavAudioFormat(), true);   // the factory library is WAV
    }

    /** Decodes the whole file into the thumbnail on the message thread, once per name. ponytail: a long loop is a few
        hundred KB to a few MB, a fraction of a frame's worth of work; a background thumbnail source if libraries get big. */
    void Waveform::show (const juce::String& name)
    {
        thumbnail.clear();
        drawnName = {};

        if (name.isEmpty() || services.sampleBytes == nullptr)
            return;

        const auto bytes = services.sampleBytes (name);

        if (bytes.getSize() == 0)
            return;

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (bytes, true)));

        if (reader == nullptr || reader->lengthInSamples <= 0)
            return;

        const auto frames = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> audio ((int) reader->numChannels, frames);
        reader->read (&audio, 0, frames, 0, true, true);
        thumbnail.reset ((int) reader->numChannels, reader->sampleRate, reader->lengthInSamples);
        thumbnail.addBlock (0, audio, 0, frames);
        drawnName = name;
    }

    void Waveform::update (const render::ComponentProps& p, const render::RenderContext& ctx)
    {
        if (ctx.statementOpen)   // the name may be half written: wait for the whole statement
            return;

        const auto name = p.props["name"].toString();

        if (name != requestedName)
        {
            requestedName = name;
            show (name);
            repaint();
        }
    }

    int Waveform::getPreferredWidth (int maxWidth)   { return std::min (maxWidth, wavePreferredWidthPx); }
    int Waveform::getPreferredHeight (int)           { return waveLabelHeightPx + waveLabelGapPx + waveHeightPx; }

    void Waveform::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        auto area = getLocalBounds();
        auto label = area.removeFromTop (waveLabelHeightPx);
        area.removeFromTop (waveLabelGapPx);

        g.setFont (roleFont (t.type.tiny));
        g.setColour (t.ink);
        g.drawText (requestedName.toUpperCase(), label, juce::Justification::centredLeft, true);

        g.setColour (t.hairline);
        g.drawRect (area, 1);

        if (thumbnail.getTotalLength() > 0.0)
        {
            g.setColour (t.meter);
            thumbnail.drawChannels (g, area.reduced (2), 0.0, thumbnail.getTotalLength(), 1.0f);
        }
    }

    void registerWaveform (render::ComponentRegistry& registry, WaveformServices& services)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"name":{"type":"string"}},"required":["name"],"additionalProperties":false})");

        registry.add ({ "Waveform", schema,
                        "The outline of one library sample, drawn under its name. name is a sample name from list_samples "
                        "(for example \"kick_deep\" or \"loop_straight_120\"). It only shows; nothing a person does changes it.",
                        {},
                        [&services] { return std::make_unique<Waveform>(services); } });
    }
}
