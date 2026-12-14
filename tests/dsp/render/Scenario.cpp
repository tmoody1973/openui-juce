#include "Scenario.h"

namespace dspcore
{
    namespace
    {
        /** Test device: leaves the buffer untouched. Proves the CLI plumbing is bit-exact. */
        class ScenarioPassthrough final : public Device
        {
        public:
            void prepare (double, int) override {}
            void reset() noexcept override {}
            void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override {}
        };

        /** Test device: writes the first note event's on/channel/velocity into the first samples
            (on?1:0, channel/16, velocity/127) so a scenario's MIDI parsing can be measured. */
        class ScenarioMidiProbe final : public Device
        {
        public:
            void prepare (double, int) override {}
            void reset() noexcept override {}
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override
            {
                for (const auto meta : midi)
                {
                    const auto m = meta.getMessage();

                    if (a.getNumChannels() > 0 && a.getNumSamples() >= 3 && m.isNoteOnOrOff())
                    {
                        a.setSample (0, 0, m.isNoteOn() ? 1.0f : 0.0f);
                        a.setSample (0, 1, (float) m.getChannel() / 16.0f);
                        a.setSample (0, 2, (float) m.getVelocity() / 127.0f);
                        return;
                    }
                }
            }
        };

        /** Test device: the 12-bit stage (spec 5 step 2) alone over the input. */
        class ScenarioLofiQuantise final : public Device
        {
        public:
            void prepare (double, int) override {}
            void reset() noexcept override {}
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override
            {
                for (int c = 0; c < a.getNumChannels(); ++c)
                    for (int i = 0; i < a.getNumSamples(); ++i)
                        a.setSample (c, i, quantise12 (a.getSample (c, i)));
            }
        };

        /** Test device: the 26,040 Hz zero-order hold (spec 5 step 1) alone over the input. */
        class ScenarioLofiRate final : public Device
        {
        public:
            void prepare (double fs, int) override { for (auto& h : hold) h.prepare (fs); }
            void reset() noexcept override { for (auto& h : hold) h.reset(); }
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override
            {
                for (int c = 0; c < juce::jmin (2, a.getNumChannels()); ++c)
                    for (int i = 0; i < a.getNumSamples(); ++i)
                        a.setSample (c, i, hold[(size_t) c].process (a.getSample (c, i)));
            }

        private:
            std::array<RateHold, 2> hold;
        };

        /** CLI kinds "kweighting" (the coefficients the tap uses at this rate) and "kweighting_derived" (the
            bilinear-transform path at any rate, for A3): the K-weighting filter alone over the input. */
        class ScenarioKWeighting final : public Device
        {
        public:
            explicit ScenarioKWeighting (bool forceDerived) : derived (forceDerived) {}
            void prepare (double fs, int) override { filter.prepare (derived ? KWeighting::derive (fs) : KWeighting::coefficientsFor (fs)); }
            void reset() noexcept override { filter.reset(); }
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override
            {
                for (int c = 0; c < juce::jmin (2, a.getNumChannels()); ++c)
                    for (int i = 0; i < a.getNumSamples(); ++i)
                        a.setSample (c, i, (float) filter.process (c, (double) a.getSample (c, i)));
            }

        private:
            bool derived;
            KWeighting filter;
        };

        /** JSON has no infinities: silence (-inf LUFS) is written as null. */
        juce::var scenarioNumber (double v) { return std::isfinite (v) ? juce::var (v) : juce::var(); }

        /** CLI kind "analysis": the tap on the input, audio passed through unchanged; meters read after each block.
            Also keeps every read's momentary and short-term values (A5: "at every meter update") and the capture. */
        class ScenarioAnalysis final : public Device, public ScenarioMeterSource
        {
        public:
            void prepare (double fs, int block) override { tap.prepare (fs, block); }
            void reset() noexcept override {}
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer&) noexcept DSPCORE_NONBLOCKING override { tap.push (a); }

            void readMeters() override
            {
                last = tap.read();
                momentarySeries.add (scenarioNumber (last.momentary));
                shortTermSeries.add (scenarioNumber (last.shortTerm));
            }

            juce::var meters() const override
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("meter_peak_l", last.peakDb[0]);
                o->setProperty ("meter_peak_r", last.peakDb[1]);
                o->setProperty ("meter_rms_l", last.rmsDb[0]);
                o->setProperty ("meter_rms_r", last.rmsDb[1]);
                o->setProperty ("loudness_momentary", scenarioNumber (last.momentary));
                o->setProperty ("loudness_shortterm", scenarioNumber (last.shortTerm));
                o->setProperty ("loudness_integrated", scenarioNumber (last.integrated));
                o->setProperty ("true_peak", scenarioNumber (last.truePeakDb));
                o->setProperty ("momentary_series", momentarySeries);
                o->setProperty ("shortterm_series", shortTermSeries);
                o->setProperty ("capture", captureVar());
                juce::Array<juce::var> bands;

                for (auto b : last.spectrum)
                    bands.add ((double) b);

                o->setProperty ("spectrum", bands);
                return juce::var (o);
            }

        private:
            /** capture_loudness since the start (spec 3.6): max true peak since the reset, not the latest block's. */
            juce::var captureVar() const
            {
                const auto c = tap.capture (Standard::ebuR128);
                auto* o = new juce::DynamicObject();
                o->setProperty ("integrated", scenarioNumber (c.integrated));
                o->setProperty ("max_true_peak", scenarioNumber (c.maxTruePeakDb));
                o->setProperty ("max_momentary", scenarioNumber (c.maxMomentary));
                o->setProperty ("max_shortterm", scenarioNumber (c.maxShortTerm));
                return juce::var (o);
            }

            AnalysisTap tap;
            AnalysisReadout last;
            juce::Array<juce::var> momentarySeries, shortTermSeries;
        };

        /** CLI kind "synth": the voices and the filter in series, as the graph chains them. */
        class ScenarioSynthChain final : public Device
        {
        public:
            explicit ScenarioSynthChain (const SynthRefs& r) : voices (r), filter (r) {}
            void prepare (double fs, int block) override { voices.prepare (fs, block); filter.prepare (fs, block); }
            void reset() noexcept override { voices.reset(); filter.reset(); }
            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer& midi) noexcept DSPCORE_NONBLOCKING override
            {
                voices.process (a, midi);
                filter.process (a, midi);
            }

        private:
            SynthDevice voices;
            SynthFilter filter;
        };

        juce::var scenarioRead (const juce::File& file)
        {
            juce::var v;

            if (! juce::JSON::parse (file.loadFileAsString(), v).wasOk() || ! v.isObject())
                throw std::runtime_error ("cannot parse scenario " + file.getFullPathName().toStdString());

            return v;
        }

        void scenarioReadObjectNumbers (const juce::var& v, std::vector<std::pair<juce::String, double>>& out)
        {
            if (auto* o = v.getDynamicObject())
                for (auto& p : o->getProperties())
                    out.emplace_back (p.name.toString(), (double) p.value);
        }

        Sequencer::Pattern scenarioPattern (const std::vector<int>& steps)
        {
            Sequencer::Pattern p {};

            for (size_t i = 0; i < juce::jmin (steps.size(), p.size()); ++i)
                p[i] = (uint8_t) juce::jlimit (0, 127, steps[i]);

            return p;
        }

        /** CLI kind "engine" (deviceIndex 1: instrument, 2: effect target): the whole engine, graph and MIDI
            router included, with its own sample store. No playhead: the sequencer runs on its internal clock. */
        class ScenarioEngine final : public Device, public ScenarioStateful
        {
        public:
            ScenarioEngine (const ParamRefs& refs, bool effectTarget, const DeviceServices& services) : engine (refs, effectTarget)
            {
                for (auto& [pad, path] : services.padFiles)
                    if (const auto r = engine.loadFile (pad.getIntValue() - 1, juce::File (path)); ! r.ok)
                        throw std::runtime_error ("engine pad " + pad.toStdString() + ": " + r.reason.toStdString());

                if (! services.active.isEmpty())
                    for (int i = 0; i < numDeviceIds; ++i)
                        engine.setActive ((DeviceId) i, services.active.contains (deviceName ((DeviceId) i)));

                for (auto& [pad, steps] : services.patterns)
                    if (! engine.sequencer().setPattern (pad - 1, scenarioPattern (steps)))
                        throw std::runtime_error ("engine pattern for pad " + std::to_string (pad) + " refused");
            }

            void prepare (double fs, int block) override
            {
                engine.prepare (fs, block);
                midi.ensureSize (8192);   // so the per-block copy below never grows the buffer
            }

            void reset() noexcept override {}
            int latencySamples() const noexcept override { return engine.latencySamples(); }

            void process (juce::AudioBuffer<float>& a, const juce::MidiBuffer& m) noexcept DSPCORE_NONBLOCKING override
            {
                midi.clear();   // the engine takes the host's mutable buffer; copied into reserved space, no allocation
                midi.addEvents (m, 0, -1, 0);
                engine.process (a, midi, nullptr);
            }

            juce::ValueTree saveState() const override { return engine.saveState(); }

            void restoreState (const juce::ValueTree& tree) override
            {
                engine.restoreState (tree);

                if (const auto failures = engine.loadPadSampleRefs(); ! failures.isEmpty())
                    throw std::runtime_error ("restore: " + failures.joinIntoString ("; ").toStdString());
            }

        private:
            Engine engine;
            juce::MidiBuffer midi;
        };
    }

    Scenario parseScenario (const juce::File& file)
    {
        const auto v = scenarioRead (file);
        Scenario s;

        s.sampleRate = (double) v.getProperty ("sampleRate", s.sampleRate);
        s.lengthSamples = (int) v.getProperty ("lengthSamples", 0);
        s.device = v.getProperty ("device", {}).toString();
        s.deviceIndex = (int) v.getProperty ("deviceIndex", 1);
        s.input = v.getProperty ("input", {}).toString();
        s.output = v.getProperty ("output", {}).toString();
        s.report = v.getProperty ("report", {}).toString();

        if (auto* sizes = v.getProperty ("blockSizes", {}).getArray())
        {
            s.blockSizes.clear();

            for (auto& b : *sizes)
                s.blockSizes.push_back (juce::jmax (1, (int) b));
        }

        scenarioReadObjectNumbers (v.getProperty ("params", {}), s.params);

        if (auto* a = v.getProperty ("paramChanges", {}).getArray())
            for (auto& c : *a)
                s.paramChanges.push_back ({ (int) c["sample"], c["id"].toString(), (double) c["value"],
                                            (bool) c.getProperty ("normalised", false) });

        if (auto* a = v.getProperty ("midi", {}).getArray())
            for (auto& m : *a)
            {
                const MidiEvent d;
                s.midi.push_back ({ (int) m.getProperty ("sample", d.sample), (int) m.getProperty ("channel", d.channel),
                                    (int) m.getProperty ("note", d.note), (int) m.getProperty ("velocity", d.velocity),
                                    (bool) m.getProperty ("on", d.on) });
            }

        if (auto* o = v.getProperty ("samples", {}).getDynamicObject())
            for (auto& p : o->getProperties())
                s.samples.emplace_back (p.name.toString(), p.value.toString());

        if (auto* a = v.getProperty ("swaps", {}).getArray())
            for (auto& w : *a)
                s.swaps.push_back ({ (int) w.getProperty ("sample", 0), (int) w.getProperty ("pad", 1), w.getProperty ("path", {}).toString() });

        if (auto* a = v.getProperty ("active", {}).getArray())
            for (auto& n : *a)
                s.active.add (n.toString());

        const auto clock = v.getProperty ("hostClock", {});
        s.hostClock = clock.isObject();
        s.hostBpm = (double) clock.getProperty ("bpm", s.hostBpm);
        s.hostPpqStart = (double) clock.getProperty ("ppqStart", 0.0);
        s.hostPlaying = (bool) clock.getProperty ("playing", false);
        s.cap = (bool) v.getProperty ("cap", false);
        s.outputFrom = juce::jmax (0, (int) v.getProperty ("outputFrom", 0));
        s.maxBlock = juce::jmax (0, (int) v.getProperty ("maxBlock", 0));

        if (auto* o = v.getProperty ("patterns", {}).getDynamicObject())
            for (auto& p : o->getProperties())
            {
                std::vector<int> steps;

                if (auto* a = p.value.getArray())
                    for (auto& x : *a)
                        steps.push_back ((int) x);

                s.patterns.emplace_back (p.name.toString().getIntValue(), std::move (steps));
            }

        if (auto* a = v.getProperty ("rateSwitches", {}).getArray())
            for (auto& r : *a)
                s.rateSwitches.push_back ({ (int) r.getProperty ("sample", 0), (double) r.getProperty ("sampleRate", 48000.0) });

        if (const auto all = v.getProperty ("allParams", {}); all.isObject())
        {
            if (auto* prefixes = all.getProperty ("prefixes", {}).getArray())
                for (auto& x : *prefixes)
                    s.allPrefixes.add (x.toString());

            s.allValue = juce::jlimit (0.0, 1.0, (double) all.getProperty ("normalised", 0.0));
        }

        s.roundTripOutput = v.getProperty ("roundTripOutput", {}).toString();
        s.writeOutput = (bool) v.getProperty ("writeOutput", true);

        if (s.output.isEmpty() || s.blockSizes.empty())
            throw std::runtime_error ("scenario needs an output path and at least one block size");

        return s;
    }

    std::unique_ptr<Device> makeDevice (const juce::String& kind, int index, const ParamRefs& refs, DeviceServices& services)
    {
        if (kind == "passthrough")
            return std::make_unique<ScenarioPassthrough>();

        if (kind == "midiprobe")
            return std::make_unique<ScenarioMidiProbe>();

        if (kind == "lofi_quantise")
            return std::make_unique<ScenarioLofiQuantise>();

        if (kind == "lofi_rate")
            return std::make_unique<ScenarioLofiRate>();

        if (kind == "pads" && services.samples != nullptr)
            return std::make_unique<PadsDevice> (refs.pads, refs.pad, refs.seq, *services.samples);

        if (kind == "master")
            return std::make_unique<MasterDevice> (refs.master);

        if (kind == "engine")
            return std::make_unique<ScenarioEngine> (refs, index == 2, services);

        if (kind == "analysis")
            return std::make_unique<ScenarioAnalysis>();

        if (kind == "kweighting" || kind == "kweighting_derived")
            return std::make_unique<ScenarioKWeighting> (kind == "kweighting_derived");

        if (kind == "fx")   // one effect slot (deviceIndex 1 to 8); engines come from the table of kinds
        {
            if (index < 1 || index > numFx)
                throw std::runtime_error ("deviceIndex " + std::to_string (index) + " is out of range for \"fx\" (1 to " + std::to_string (numFx) + ")");

            auto slot = std::make_unique<FxSlot> (refs.fx[(size_t) (index - 1)]);
            slot->setBpm (services.bpm);
            return slot;
        }

        const auto isSynthKind = kind == "synth" || kind == "synthvoices" || kind == "synthfilter";

        if (isSynthKind && (index < 1 || index > numSynths))
            throw std::runtime_error ("deviceIndex " + std::to_string (index) + " is out of range for \"" + kind.toStdString()
                                      + "\" (1 to " + std::to_string (numSynths) + ")");

        const auto synthIndex = index - 1;

        if (kind == "synth")
            return std::make_unique<ScenarioSynthChain> (refs.synth[(size_t) synthIndex]);

        if (kind == "synthvoices")   // pre-filter output
            return std::make_unique<SynthDevice> (refs.synth[(size_t) synthIndex]);

        if (kind == "synthfilter")   // the filter alone over the scenario's input audio (S5)
            return std::make_unique<SynthFilter> (refs.synth[(size_t) synthIndex]);

        return nullptr;
    }
}
