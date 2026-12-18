#include "Scenario.h"

#include <ctime>

#if DSP_RENDER_COUNTS_ALLOCATIONS
 #include "../../dsp_tests/AllocCounter.h"
#endif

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

    using RenderParams = std::vector<std::unique_ptr<juce::RangedAudioParameter>>;

    void renderSetParam (const RenderParams& all, const juce::String& id, double value, bool normalised = false)
    {
        for (auto& p : all)
            if (p->getParameterID() == id)
                return p->setValue (normalised ? (float) juce::jlimit (0.0, 1.0, value) : p->convertTo0to1 ((float) value));

        throw std::runtime_error ("unknown parameter " + id.toStdString());
    }

    /** "allParams" (X3) first, then "params": explicit values win. */
    void renderSetInitialParams (const Scenario& s, const RenderParams& all)
    {
        if (s.allValue >= 0.0)
            for (auto& p : all)
                for (auto& prefix : s.allPrefixes)
                    if (p->getParameterID().startsWith (prefix))
                        p->setValue ((float) s.allValue);

        for (auto& [id, v] : s.params)
            renderSetParam (all, id, v);
    }

    /** CPU time of this thread (X3's silence-vs-noise check is about the processing cost, not the wall clock). */
    double renderThreadCpuSeconds()
    {
        timespec ts {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
        return (double) ts.tv_sec + 1.0e-9 * (double) ts.tv_nsec;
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

    struct RenderRun
    {
        dspcore::Device& device;
        dspcore::SampleStore& store;
        const RenderParams& all;
        int maxBlock = 512;
        juce::Array<juce::var> latencies;   // the device's latency after each rate switch
        int allocs = 0, frees = 0;          // heap events inside process() (macOS build only)
    };

    /** process() for one block, counting heap events on this thread where the counter exists (spec 6). */
    void renderProcess (RenderRun& run, juce::AudioBuffer<float>& block, const juce::MidiBuffer& midi)
    {
       #if DSP_RENDER_COUNTS_ALLOCATIONS
        alloccounter::begin();
        run.device.process (block, midi);
        const auto c = alloccounter::end();
        run.allocs += c.allocs;
        run.frees += c.frees;
       #else
        run.device.process (block, midi);
       #endif
    }

    /** Whether the counter sees a known allocation here: false off macOS and under ASan, which bypasses libmalloc. */
    bool renderCounterWorks()
    {
       #if DSP_RENDER_COUNTS_ALLOCATIONS
        alloccounter::begin();
        { const std::unique_ptr<int> probe (new int (1)); }
        const auto c = alloccounter::end();
        return c.allocs >= 1 && c.frees >= 1;
       #else
        return false;
       #endif
    }

    void renderWriteReport (const Scenario& s, int latency, const juce::Array<juce::var>& loads, const juce::var& meters,
                            const RenderRun& run, double cpuSeconds)
    {
        if (s.report.isEmpty())
            return;

        auto* o = new juce::DynamicObject();
        o->setProperty ("latencySamples", latency);
        o->setProperty ("latencyAfterSwitch", run.latencies);   // one per rate switch, in order
        o->setProperty ("processCpuSeconds", cpuSeconds);
        o->setProperty ("processAllocs", renderCounterWorks() ? juce::var (run.allocs) : juce::var());   // null: no counter
        o->setProperty ("processFrees", renderCounterWorks() ? juce::var (run.frees) : juce::var());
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

    /** Samples until the next block boundary: the block size, cut at the end and at the next rate switch. */
    int renderBlockLength (const Scenario& s, size_t blockIndex, int pos, int total)
    {
        auto len = juce::jmin (s.blockSizes[blockIndex % s.blockSizes.size()], total - pos);

        for (auto& r : s.rateSwitches)
            if (r.sample > pos && r.sample < pos + len)
                len = r.sample - pos;

        return len;
    }

    /** Runs the input through the device block by block, applying rate switches, swaps, parameter changes and the
        host clock. */
    void renderBlocks (const Scenario& s, RenderRun& run, juce::AudioBuffer<float>& audio)
    {
        auto* pads = dynamic_cast<dspcore::PadsDevice*> (&run.device);
        auto* meterSource = dynamic_cast<dspcore::ScenarioMeterSource*> (&run.device);
        int pos = 0;
        size_t blockIndex = 0;
        auto rate = s.sampleRate;
        const juce::ScopedNoDenormals noDenormals;   // the product's floating-point mode (SixteenProcessor.cpp:45)

        while (pos < audio.getNumSamples())
        {
            const auto len = renderBlockLength (s, blockIndex++, pos, audio.getNumSamples());

            for (auto& r : s.rateSwitches)
                if (r.sample == pos)
                {
                    rate = r.sampleRate;
                    run.device.prepare (rate, run.maxBlock);   // spec 4: prepareToPlay rebuilds everything
                    run.device.reset();
                    run.latencies.add (run.device.latencySamples());
                }

            for (auto& w : s.swaps)
                if (w.sample >= pos && w.sample < pos + len)
                    run.store.load (w.pad - 1, juce::File (w.path));

            for (auto& c : s.paramChanges)
                if (c.sample >= pos && c.sample < pos + len)
                    renderSetParam (run.all, c.id, c.value, c.normalised);

            if (pads != nullptr && s.hostClock)   // the test host's playhead: ppq from the absolute sample position
                pads->sequencer().clock().setHost (s.hostPpqStart + (double) pos * s.hostBpm / (60.0 * rate),
                                                   s.hostBpm, s.hostPlaying);

            juce::AudioBuffer<float> block (audio.getArrayOfWritePointers(), audio.getNumChannels(), pos, len);
            const auto midi = renderMidiFor (s, pos, len);
            renderProcess (run, block, midi);
            pos += len;

            if (meterSource != nullptr)
                meterSource->readMeters();
        }
    }

    /** The saved tree as a host keeps it: the device's state plus every parameter's value, through bytes. */
    juce::ValueTree renderSaveState (const dspcore::ScenarioStateful& device, const RenderParams& all)
    {
        auto tree = device.saveState();
        juce::ValueTree params (dspcore::savedstate::params);

        for (auto& p : all)
            params.appendChild (juce::ValueTree ("PARAM", { { "id", p->getParameterID() }, { "value", p->getValue() } }), nullptr);

        tree.appendChild (params, nullptr);
        juce::MemoryOutputStream bytes;
        tree.writeToStream (bytes);
        return juce::ValueTree::readFromData (bytes.getData(), bytes.getDataSize());
    }

    /** R2: a new parameter set and device of the same kind, given only the saved tree, render the same input. */
    void renderRoundTrip (const Scenario& s, const juce::ValueTree& saved, juce::AudioFormatManager& formats, int maxBlock)
    {
        RenderParams all;
        const auto refs = dspcore::addParameters (all);
        dspcore::SampleStore store;
        dspcore::DeviceServices services;   // nothing from the scenario: everything comes from the tree
        services.samples = &store;
        auto device = dspcore::makeDevice (s.device, s.deviceIndex, refs, services);
        auto* stateful = dynamic_cast<dspcore::ScenarioStateful*> (device.get());

        if (stateful == nullptr)
            throw std::runtime_error ("roundTripOutput needs a device with saved state (\"engine\")");

        for (const auto& p : saved.getChildWithName (dspcore::savedstate::params))
            for (auto& param : all)
                if (param->getParameterID() == p["id"].toString())
                    param->setValue ((float) p["value"]);

        stateful->restoreState (saved);
        device->prepare (s.sampleRate, maxBlock);
        device->reset();
        auto audio = renderLoadInput (s, formats);
        RenderRun run { *device, store, all, maxBlock, {} };
        renderBlocks (s, run, audio);
        renderWrite (juce::File (s.roundTripOutput), audio, s.sampleRate, s.outputFrom);
    }

    std::unique_ptr<dspcore::Device> renderMakeDevice (const Scenario& s, const dspcore::ParamRefs& refs, dspcore::SampleStore& store)
    {
        dspcore::DeviceServices services;
        services.bpm = s.hostBpm;
        services.samples = &store;
        services.padFiles = s.samples;
        services.active = s.active;
        services.patterns = s.patterns;
        auto device = dspcore::makeDevice (s.device, s.deviceIndex, refs, services);

        if (device == nullptr)
            throw std::runtime_error ("unknown device kind \"" + s.device.toStdString() + "\"");

        return device;
    }

    int renderRun (const juce::File& scenarioFile)
    {
        const auto s = dspcore::parseScenario (scenarioFile);
        RenderParams all;
        const auto refs = dspcore::addParameters (all);

        dspcore::SampleStore store;
        store.setCapEnabled (s.cap);
        const auto loads = renderLoadSamples (s, store);
        auto device = renderMakeDevice (s, refs, store);
        renderSetInitialParams (s, all);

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

        RenderRun run { *device, store, all, maxBlock, {} };
        const auto cpuStart = renderThreadCpuSeconds();
        renderBlocks (s, run, audio);
        const auto cpuSeconds = renderThreadCpuSeconds() - cpuStart;
        auto* meterSource = dynamic_cast<dspcore::ScenarioMeterSource*> (device.get());
        if (s.writeOutput)
            renderWrite (juce::File (s.output), audio, s.sampleRate, s.outputFrom);

        renderWriteReport (s, device->latencySamples(), loads, meterSource != nullptr ? meterSource->meters() : juce::var(),
                           run, cpuSeconds);

        if (s.roundTripOutput.isNotEmpty())
            if (auto* stateful = dynamic_cast<dspcore::ScenarioStateful*> (device.get()))
                renderRoundTrip (s, renderSaveState (*stateful, all), formats, maxBlock);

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
