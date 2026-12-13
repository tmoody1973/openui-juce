#include "Scenario.h"

// dsp_render <scenario.json>: renders one scenario through one device and writes the output
// WAV (32-bit float) and a report JSON. Exit 0 on success, 2 on any error.
namespace
{
    using dspcore::Scenario;

    juce::AudioBuffer<float> renderLoadInput (const Scenario& s, juce::AudioFormatManager& formats)
    {
        if (s.input.isEmpty())
            return juce::AudioBuffer<float> (2, s.lengthSamples);

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (s.input)));

        if (reader == nullptr)
            throw std::runtime_error ("cannot read input " + s.input.toStdString());

        const auto n = s.lengthSamples > 0 ? juce::jmin ((int) reader->lengthInSamples, s.lengthSamples) : (int) reader->lengthInSamples;
        juce::AudioBuffer<float> in ((int) reader->numChannels, s.lengthSamples > 0 ? s.lengthSamples : n);
        in.clear();
        reader->read (&in, 0, n, 0, true, true);
        return in;
    }

    void renderSetParam (const std::vector<std::unique_ptr<juce::RangedAudioParameter>>& all, const juce::String& id, double plain)
    {
        for (auto& p : all)
            if (p->getParameterID() == id)
                return p->setValue (p->convertTo0to1 ((float) plain));

        throw std::runtime_error ("unknown parameter " + id.toStdString());
    }

    juce::MidiBuffer renderMidiFor (const Scenario& s, int start, int len)
    {
        juce::MidiBuffer mb;

        for (auto& e : s.midi)
            if (e.sample >= start && e.sample < start + len)
                mb.addEvent (e.on ? juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) e.velocity)
                                  : juce::MidiMessage::noteOff (e.channel, e.note),
                             e.sample - start);

        return mb;
    }

    void renderWrite (const juce::File& out, const juce::AudioBuffer<float>& buf, double sampleRate, int from)
    {
        out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = out.createOutputStream();

        if (stream == nullptr)
            throw std::runtime_error ("cannot write " + out.getFullPathName().toStdString());

        const auto options = juce::AudioFormatWriterOptions{}
                                 .withSampleRate (sampleRate)
                                 .withNumChannels (buf.getNumChannels())
                                 .withBitsPerSample (32)
                                 .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto w = wav.createWriterFor (stream, options);

        if (w == nullptr)
            throw std::runtime_error ("cannot create WAV writer");

        from = juce::jmin (from, buf.getNumSamples());
        w->writeFromAudioSampleBuffer (buf, from, buf.getNumSamples() - from);
    }

    /** Loads the scenario's samples in file order ("samples": {"<1-based pad>": "<path>"}); one entry per load. */
    juce::Array<juce::var> renderLoadSamples (const Scenario& s, dspcore::SampleStore& store)
    {
        juce::Array<juce::var> loads;

        for (auto& [pad, path] : s.samples)
        {
            const auto r = store.load (pad.getIntValue() - 1, juce::File (path));
            auto* o = new juce::DynamicObject();
            o->setProperty ("pad", pad.getIntValue());
            o->setProperty ("path", path);
            o->setProperty ("ok", r.ok);
            o->setProperty ("reason", r.reason);
            o->setProperty ("neededSeconds", r.neededSeconds);
            o->setProperty ("remainingSeconds", r.remainingSeconds);
            loads.add (juce::var (o));
        }

        return loads;
    }

    void renderWriteReport (const Scenario& s, int latency, const juce::Array<juce::var>& loads, const juce::var& meters)
    {
        if (s.report.isEmpty())
            return;

        auto* o = new juce::DynamicObject();
        o->setProperty ("latencySamples", latency);
        o->setProperty ("meters", meters.isObject() ? meters : juce::var (new juce::DynamicObject()));
        o->setProperty ("loads", loads);
        o->setProperty ("diagnostics", juce::Array<juce::var>());
        juce::File (s.report).replaceWithText (juce::JSON::toString (juce::var (o)));
    }

    /** Gives the pads device its patterns ("patterns": 1-based pad -> velocities, missing steps 0). */
    void renderSetPatterns (const Scenario& s, dspcore::PadsDevice& pads)
    {
        for (auto& [pad, steps] : s.patterns)
        {
            dspcore::Sequencer::Pattern p {};

            for (size_t i = 0; i < juce::jmin (steps.size(), p.size()); ++i)
                p[i] = (uint8_t) juce::jlimit (0, 127, steps[i]);

            if (! pads.sequencer().setPattern (pad - 1, p))
                throw std::runtime_error ("pattern for pad " + std::to_string (pad) + " refused");
        }
    }

    /** Runs the input through the device block by block, applying swaps, parameter changes and the host clock. */
    void renderBlocks (const Scenario& s, dspcore::Device& device, juce::AudioBuffer<float>& audio, dspcore::SampleStore& store,
                       const std::vector<std::unique_ptr<juce::RangedAudioParameter>>& all)
    {
        auto* pads = dynamic_cast<dspcore::PadsDevice*> (&device);
        auto* meterSource = dynamic_cast<dspcore::ScenarioMeterSource*> (&device);
        int pos = 0;
        size_t blockIndex = 0;
        const juce::ScopedNoDenormals noDenormals;   // the product's floating-point mode (SixteenProcessor.cpp:45)

        while (pos < audio.getNumSamples())
        {
            const auto len = juce::jmin (s.blockSizes[blockIndex++ % s.blockSizes.size()], audio.getNumSamples() - pos);

            for (auto& w : s.swaps)
                if (w.sample >= pos && w.sample < pos + len)
                    store.load (w.pad - 1, juce::File (w.path));

            for (auto& c : s.paramChanges)
                if (c.sample >= pos && c.sample < pos + len)
                    renderSetParam (all, c.id, c.value);

            if (pads != nullptr && s.hostClock)   // the test host's playhead: ppq from the absolute sample position
                pads->sequencer().clock().setHost (s.hostPpqStart + (double) pos * s.hostBpm / (60.0 * s.sampleRate),
                                                   s.hostBpm, s.hostPlaying);

            juce::AudioBuffer<float> block (audio.getArrayOfWritePointers(), audio.getNumChannels(), pos, len);
            device.process (block, renderMidiFor (s, pos, len));
            pos += len;

            if (meterSource != nullptr)
                meterSource->readMeters();
        }
    }

    int renderRun (const juce::File& scenarioFile)
    {
        const auto s = dspcore::parseScenario (scenarioFile);
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> all;
        const auto refs = dspcore::addParameters (all);

        dspcore::SampleStore store;
        store.setCapEnabled (s.cap);
        const auto loads = renderLoadSamples (s, store);

        dspcore::DeviceServices services;
        services.bpm = s.hostBpm;
        services.samples = &store;
        services.padFiles = s.samples;
        services.active = s.active;
        auto device = dspcore::makeDevice (s.device, s.deviceIndex, refs, services);

        if (device == nullptr)
            throw std::runtime_error ("unknown device kind \"" + s.device.toStdString() + "\"");

        for (auto& [id, v] : s.params)
            renderSetParam (all, id, v);

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        auto audio = renderLoadInput (s, formats);

        // The plugin's buses are stereo only (SixteenProcessor.cpp:31-39), and dsp::Chorus and dsp::Phaser
        // assert on any other channel count (juce_Chorus.h:104, juce_Phaser.h:99).
        if (s.device == "fx" && audio.getNumChannels() != 2)
            throw std::runtime_error ("the \"fx\" device needs stereo input; got " + std::to_string (audio.getNumChannels()) + " channel(s)");

        const auto maxBlock = s.maxBlock > 0 ? s.maxBlock : *std::max_element (s.blockSizes.begin(), s.blockSizes.end());
        device->prepare (s.sampleRate, maxBlock);
        device->reset();

        if (auto* pads = dynamic_cast<dspcore::PadsDevice*> (device.get()))
            renderSetPatterns (s, *pads);

        renderBlocks (s, *device, audio, store, all);
        auto* meterSource = dynamic_cast<dspcore::ScenarioMeterSource*> (device.get());
        renderWrite (juce::File (s.output), audio, s.sampleRate, s.outputFrom);
        renderWriteReport (s, device->latencySamples(), loads, meterSource != nullptr ? meterSource->meters() : juce::var());
        device.reset();
        juce::MessageManager::deleteInstance();   // the engine's graph created it (juce_AudioProcessorGraph.cpp:1965)
        return 0;
    }
}

int main (int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf (stderr, "usage: dsp_render <scenario.json>\n");
        return 2;
    }

    try
    {
        return renderRun (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "dsp_render: %s\n", e.what());
        return 2;
    }
}
