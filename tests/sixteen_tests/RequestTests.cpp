#include "../../apps/sixteen/AnalysisFeed.h"
#include "../../apps/sixteen/RequestController.h"
#include "../../apps/sixteen/SixteenProcessor.h"
#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenTools.h"
#include "../../apps/sixteen/ui/RequestBar.h"
#include "../../apps/sixteen/ui/StatusStrip.h"
#include "../../apps/sixteen/SixteenPrompt.h"

#include <openui_audio/openui_audio.h>
#include <SixteenKitData.h>

#include "FormTestHarness.h"
#include <map>
#include <tuple>
#include "LoopbackServer.h"

// Task 6: Sixteen's tools, the request controller (replay and live over a 127.0.0.1 loopback server) and the saved panel
// source. The Panel is driven headless; no window opens. No test reads or sets an environment key: the controller's live
// config is always set through setTransportConfig, and live replies are saved to a temp folder.
using namespace openui;
using sixteen::RequestController;
using Status = RequestController::Status;
using Kind = Status::Kind;

namespace
{
    juce::var kitManifest()
    {
        int size = 0;
        const auto* json = SixteenKitData::getNamedResource ("manifest_json", size);
        return juce::JSON::parse (juce::String::fromUTF8 (json, size));
    }

    bool twoDecimals (double s)  { return std::abs (s * 100.0 - std::round (s * 100.0)) < 1.0e-9; }

    juce::String fixture()
    {
        return juce::File (SIXTEEN_TEST_FIXTURES_DIR).getChildFile ("pads-synthetic.openui.txt").loadFileAsString();
    }

    juce::String padsProgram()  { return transport::parseStoredMessage (fixture()).content; }

    juce::String followUpFixture()
    {
        return juce::File (SIXTEEN_TEST_FIXTURES_DIR).getChildFile ("followup-synthetic.openui.txt").loadFileAsString();
    }

    // Two pads: the program every follow-up test edits.
    const juce::String twoPads ("root = Stack([p1, p2])\np1 = Pad(1)\np2 = Pad(2)\n");

    /** The user text of the last request a LoopbackServer saw: the JSON body's first message. */
    juce::String sentUserText (const LoopbackServer& server)
    {
        const auto raw = juce::String (server.lastRequest());
        const auto body = raw.fromFirstOccurrenceOf ("\r\n\r\n", false, false);
        return juce::JSON::parse (body)["messages"][0]["content"].toString();
    }

    audio::Pad* firstPad (juce::Component& c)
    {
        if (auto* p = dynamic_cast<audio::Pad*> (&c))
            return p;

        for (auto* child : c.getChildren())
            if (auto* found = firstPad (*child))
                return found;

        return nullptr;
    }

    lang::ToolResult callTool (lang::ToolProvider& tools, const juce::String& name, const juce::String& argsJson)
    {
        lang::ToolResult got;
        got.ok = false;
        got.code = "no answer";
        tools.call (name, juce::JSON::parse (argsJson), [&] (lang::ToolResult r) { got = std::move (r); });
        return got;
    }

    /** Calls a tool that may answer later (load_sample), then runs the message loop until it has. A tool that never answers
        returns code "no answer". */
    lang::ToolResult callToolLater (lang::ToolProvider& tools, const juce::String& name, const juce::String& argsJson, int ms = 5000)
    {
        auto got = std::make_shared<lang::ToolResult>();
        auto answered = std::make_shared<bool> (false);
        got->ok = false;
        got->code = "no answer";
        tools.call (name, juce::JSON::parse (argsJson), [got, answered] (lang::ToolResult r) { *got = std::move (r); *answered = true; });
        formtest::fmWaitFor ([answered] { return *answered; }, ms);
        return *got;
    }

    /** The signal tests/dsp_tests/PadStoreTests.cpp's padStoreQuiet makes for P12 (a 32-bit float mono WAV at 8 kHz of
        0.1 * ((i % 5) - 2)), so load_sample is measured on the same samples as the sample store's own P12. */
    juce::MemoryBlock quietWav (double seconds, double rate = 8000.0)
    {
        const auto frames = (int) std::lround (seconds * rate);
        juce::AudioBuffer<float> buf (1, frames);

        for (int i = 0; i < frames; ++i)
            buf.setSample (0, i, 0.1f * (float) ((i % 5) - 2));

        juce::MemoryBlock block;
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                           .withSampleRate (rate)
                                                           .withNumChannels (1)
                                                           .withBitsPerSample (32)
                                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            writer->writeFromAudioSampleBuffer (buf, 0, frames);
        }
        return block;
    }

    /** Library sounds for the cap tests: "p12_long" 25.9 s and "p12_short" 0.2 s, served to a processor as its factory sounds. */
    struct P12Sounds
    {
        juce::MemoryBlock longOne = quietWav (25.9), shortOne = quietWav (0.2);

        dspcore::Engine::FactoryLookup lookup() const
        {
            return [this] (const juce::String& name) -> dspcore::Engine::FactorySound
            {
                if (name == "p12_long")   return { longOne.getData(), longOne.getSize() };
                if (name == "p12_short")  return { shortOne.getData(), shortOne.getSize() };
                return {};
            };
        }

        static juce::var manifest()
        {
            return juce::JSON::parse (R"({"files":[{"name":"p12_long","seconds":25.9,"tempo":null,"key":null},
                                                  {"name":"p12_short","seconds":0.2,"tempo":null,"key":null}]})");
        }
    };

    void switchOn (SixteenProcessor& p, const juce::String& id)
    {
        if (auto* param = p.parameters().getParameter (id))
            param->setValueNotifyingHost (1.0f);
    }

    std::string sse (const juce::String& event, const juce::String& data)
    {
        return ("event: " + event + "\ndata: " + data + "\n\n").toStdString();
    }

    std::string delta (const juce::String& text)
    {
        return sse ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":"
                                              + juce::JSON::toString (juce::var (text)) + "}}");
    }

    std::string stop()  { return sse ("message_stop", "{\"type\":\"message_stop\"}"); }

    /** A Claude stream of `reply`, a few characters per event. */
    LoopbackServer::Script claudeReply (const juce::String& reply)
    {
        LoopbackServer::Script s { { 0, sse ("message_start", "{\"type\":\"message_start\"}") } };

        for (int i = 0; i < reply.length(); i += 24)
            s.push_back ({ 2, delta (reply.substring (i, i + 24)) });

        s.push_back ({ 2, stop() });
        return s;
    }

    transport::TransportConfig configFor (const LoopbackServer& server)
    {
        transport::TransportConfig c;
        c.format = transport::Format::claude;
        c.endpoint = juce::URL ("http://127.0.0.1:" + juce::String (server.port()) + "/v1/messages");
        c.model = "test-model";
        c.key = "test-key";
        return c;
    }

    juce::String problems (const std::vector<lang::Diagnostic>& ds)
    {
        juce::StringArray out;

        for (const auto& d : ds)
            out.add (d.code + ": " + d.message);

        return out.joinIntoString ("; ");
    }

    int countPads (juce::Component& c)
    {
        int n = dynamic_cast<audio::Pad*> (&c) != nullptr ? 1 : 0;

        for (auto* child : c.getChildren())
            n += countPads (*child);

        return n;
    }

    /** A headless Panel over the standard components, Pad and PadGrid, Sixteen's tools, a processor and a controller. */
    struct Rig
    {
        explicit Rig (RequestController::Recordings rec = [] (const juce::String&) { return std::optional<transport::StoredMessage>(); })
        {
            panel.setSize (960, 528);
            folder.createDirectory();
            controller = std::make_unique<RequestController> (panel, processor, [] { return juce::String ("SYS"); },
                                                              [this] (const Status& s) { statuses.push_back (s); }, std::move (rec));
            controller->setTransportConfig (std::nullopt);   // never the environment's
            controller->setRecordingsFolder (folder);
        }

        ~Rig()
        {
            controller.reset();
            folder.deleteRecursively();
        }

        bool waitForEnd (int ms = 10000)
        {
            const auto ended = formtest::fmWaitFor ([this] { return ! statuses.empty() && statuses.back().kind != Kind::streaming; }, ms);
            formtest::fmPump();
            panel.flushForTesting();
            return ended;
        }

        int pads()  { panel.flushForTesting(); return countPads (panel); }
        juce::String program()  { return panel.runtime().programText(); }
        /** Moves a host parameter the way a DAW or a knob would (setValueNotifyingHost); returns the value it now holds (real units). */
        float setHost (const juce::String& id, float value)
        {
            for (auto* p : processor.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
                {
                    ranged->setValueNotifyingHost (ranged->convertTo0to1 (value));
                    formtest::fmWaitFor ([&] { return std::abs ((double) panel.runtime().store().get ("$" + id) - ranged->convertFrom0to1 (ranged->getValue())) < 1.0e-3; }, 3000);
                    return ranged->convertFrom0to1 (ranged->getValue());
                }

            return std::nanf ("");
        }

        float hostValue (const juce::String& id) const
        {
            for (auto* p : processor.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
                    return ranged->convertFrom0to1 (ranged->getValue());

            return std::nanf ("");
        }

        juce::Array<juce::File> saved() const  { return folder.findChildFiles (juce::File::findFiles, false, "*.openui.txt"); }

        // Destroyed in reverse: the controller first, then the Panel, then what it reads.
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("sixteen-request-tests-" + juce::String::toHexString (juce::Random().nextInt64()));
        SixteenProcessor processor;
        audio::PadServices services = makeServices();
        audio::WaveformServices waveforms;
        audio::KeyboardServices keyboards;
        audio::ScopeServices scopes;
        audio::DeviceServices devices = makeDevices();
        render::ComponentRegistry registry = makeRegistry();
        std::vector<std::pair<int, std::array<int, 16>>> patternCalls;   // every set_pattern the panel's tools received
        sixteen::SixteenTools tools { [] (int, int) { return true; }, kitManifest(),
                                      [this] (int pad, const std::array<int, 16>& v)
                                      {
                                          patternCalls.push_back ({ pad, v });
                                          return processor.setToolPattern (pad, v);
                                      },
                                      {}, processor.toolRackHost(), processor.toolLoudnessHost() };
        render::Panel panel { registry, {}, tools };
        audio::ParameterBridge bridge { processor, panel };   // after the panel: destroyed before it
        std::vector<Status> statuses;
        std::unique_ptr<RequestController> controller;

    private:
        audio::PadServices makeServices()
        {
            audio::PadServices s;
            s.onPadsShown = [this] (int n) { if (controller != nullptr) controller->setPadsShown (n); };
            return s;
        }

        audio::DeviceServices makeDevices()
        {
            audio::DeviceServices d;
            d.setActive = [this] (juce::String kind, int slot, bool on) { processor.setDeviceActive (kind, slot, on); };
            d.setEffectType = [this] (int slot, juce::String type) { return processor.setDeviceEffectType (slot, type); };
            d.position = [this] (juce::String kind, int slot) { return processor.devicePosition (kind, slot); };
            d.applyStartingSettings = [this] (juce::String kind, int slot, const juce::var& settings) { return processor.applyStartingSettings (kind, slot, settings); };
            d.removed = [this] (juce::String kind, int slot) { return processor.isDeviceRemoved (kind, slot); };
            d.applySettingChanges = [this] (juce::String kind, int slot, const juce::var& settings) { return processor.applySettingChanges (kind, slot, settings); };
            d.move = [this] (juce::String kind, int slot, int position) { processor.moveDevice (kind, slot, position); };
            d.remove = [this] (juce::String kind, int slot) { processor.removeDevice (kind, slot); };
            d.source = [this] (int slot)
            {
                const auto s = processor.effectSource (slot);
                return audio::DeviceServices::Source { s.kind, s.slot, s.preFilter, s.name, s.silence };
            };
            return d;
        }

        render::ComponentRegistry makeRegistry()
        {
            render::ComponentRegistry r;
            render::registerStandardComponents (r);
            audio::registerPadComponents (r, services);
            audio::registerKnob (r);
            audio::registerProgress (r);
            audio::registerCardTitle (r);
            audio::registerWaveform (r, waveforms);
            audio::registerDevice (r, devices);
            audio::registerKeyboard (r, keyboards);
            audio::registerScope (r, scopes);
            audio::registerMeter (r);
            audio::registerSpectrum (r);
            audio::registerLoudnessMeter (r);
            return r;
        }
    };

    /** The first button inside `c` whose text is `text`. */
    juce::Button* buttonIn (juce::Component* c, const juce::String& text)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == text)
            return b;

        for (auto* child : c->getChildren())
            if (auto* found = buttonIn (child, text))
                return found;

        return nullptr;
    }

    /** Change gestures a host sees, by parameter ID. */
    struct GestureLog final : juce::AudioProcessorListener
    {
        explicit GestureLog (juce::AudioProcessor& p) : processor (p)  { processor.addListener (this); }
        ~GestureLog() override  { processor.removeListener (this); }

        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor* p, int index) override
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p->getParameters()[index]))
                began.add (ranged->getParameterID());
        }

        juce::AudioProcessor& processor;
        juce::StringArray began;
    };

    RequestController::Recordings theFixture()
    {
        return [] (const juce::String& request) { return sixteen::findRecordingIn ({ fixture() }, request); };
    }
}

class RequestTests final : public juce::UnitTest
{
public:
    RequestTests() : juce::UnitTest ("Sixteen requests", "sixteen") {}

    void runTest() override
    {
        tools();
        loadSample();
        audition();
        replay();
        live();
        followUps();
        groove();
        grooveLayout();
        synthLayout();
        synthControls();
        startingSettings();
        broadcast();
        savedState();
        rackEdits();
        signalPath();
        spokenEdits();
    }

private:
    /** S7: `capture_loudness` from the processor's loudness history and the analysis tap, and request 7's example panel. */
    void broadcast()
    {
        const auto play = [] (SixteenProcessor& p, int blocks)
        {
            juce::AudioBuffer<float> buffer (p.getTotalNumOutputChannels(), 512);

            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer midi;

                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110), 0);   // a held synth note: sound before the kit loads

                if (b % 24 == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 10);

                buffer.clear();
                p.processBlock (buffer, midi);
            }
        };

        beginTest ("capture_loudness matches the analysis readout");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, {}, p.toolLoudnessHost());
            p.prepareToPlay (48000.0, 512);

            // Before any sound: silence is null, never -inf, and nothing is in the history.
            p.drainAnalysisForTesting();
            const auto quiet = callTool (t, "capture_loudness", "{}");
            expect (quiet.ok, quiet.message);
            expect (quiet.data["integrated"].isVoid() && quiet.data["truePeak"].isVoid(), "silence answers null: " + juce::JSON::toString (quiet.data, true));
            expect (quiet.data["history"].isArray() && quiet.data["history"].getArray()->isEmpty(), "no history yet");
            expect (juce::JSON::toString (quiet.data).containsIgnoreCase ("inf") == false, "no inf in the JSON");

            // 3 s of sound, then one drain (as the 30 Hz timer would): the tool answers what that drain read.
            play (p, 3 * 48000 / 512);
            p.drainAnalysisForTesting();
            const auto readout = p.latestReadout();
            const auto report = p.getEngine().analysis().capture (dspcore::Standard::ebuR128);
            expect (std::isfinite (readout.integrated) && std::isfinite (readout.shortTerm), "the engine made sound");

            const auto r = callTool (t, "capture_loudness", "{}");
            expect (r.ok, r.message);
            const auto* keys = r.data.getDynamicObject();
            expect (keys != nullptr && keys->getProperties().size() == 4, "integrated, truePeak, history, loudest only (no range: dsp-spec 3.6 does not measure LRA)");
            expect (! r.data.hasProperty ("range"));
            expectWithinAbsoluteError ((double) r.data["integrated"], readout.integrated, 0.05, "integrated is the readout's, to 0.1 LU");
            expectWithinAbsoluteError ((double) r.data["truePeak"], report.maxTruePeakDb, 0.05, "true peak is the max since the capture began, to 0.1 dB");
            expect ((double) r.data["truePeak"] >= readout.truePeakDb - 0.05, "no lower than the latest block's");

            const auto* history = r.data["history"].getArray();
            const auto* loudest = r.data["loudest"].getArray();
            expect (history != nullptr && history->size() == 1, "one drain with sound: one point");
            expect (loudest != nullptr && loudest->size() == 1, "and it is the loudest moment");

            if (history != nullptr && history->size() == 1 && loudest != nullptr && loudest->size() == 1)
            {
                const auto& point = history->getReference (0);
                expectWithinAbsoluteError ((double) point["lufs"], readout.shortTerm, 0.05, "the point is the drain's short-term loudness");
                expect (point["t"].isDouble() || point["t"].isInt(), "t is a number of seconds");
                expectEquals (juce::JSON::toString (loudest->getReference (0)), juce::JSON::toString (point));
            }

            const auto extra = callTool (t, "capture_loudness", R"({"standard": "atsc"})");
            expect (! extra.ok && extra.code == "tool-error", "capture_loudness takes no arguments");

            sixteen::SixteenTools none ([] (int, int) { return true; }, kitManifest());
            const auto refused = callTool (none, "capture_loudness", "{}");
            expect (! refused.ok && refused.code == "tool-error", "a host with no loudness is a tool error");
        }

        beginTest ("request 7: the broadcast example parses, mounts and shows capture_loudness");
        {
            Rig r;
            r.bridge.addReadOnly (sixteen::analysisNames());
            sixteen::publishAnalysis (r.bridge, r.processor.latestReadout());
            r.panel.push ("root = Stack([broadcast])\n" + sixteenBroadcastProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            const auto prompt = sixteenSystemPrompt (r.registry, kitManifest());
            expect (prompt.contains (sixteenBroadcastProgram()), "the prompt teaches exactly this text");
            expect (prompt.contains ("-23 LUFS") && prompt.contains ("-1 dBTP"), "the default target is EBU R128: -23 LUFS integrated, -1 dBTP");
            expect (dynamic_cast<audio::LoudnessMeter*> (r.panel.reconciler().find ("loudMeter")) != nullptr, "a LoudnessMeter bound to the loudness read-only names");

            for (const auto* name : { "loudVerdict", "loudChart", "loudMoments" })
                expect (r.panel.reconciler().find (name) != nullptr, juce::String (name) + " mounted");
        }
    }

    /** S4: `audition_sample` through the preview player, every name a person can click, and the stop rules. */
    void audition()
    {
        const auto blocks = [] (SixteenProcessor& p, int count)
        {
            juce::AudioBuffer<float> buffer (p.getTotalNumOutputChannels(), 512);
            juce::MidiBuffer midi;

            for (int i = 0; i < count; ++i)
            {
                buffer.clear();
                p.processBlock (buffer, midi);
            }
        };

        beginTest ("audition_sample plays a loop");
        {
            SixteenProcessor p;
            p.prepareToPlay (48000.0, 512);
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());

            const auto r = callToolLater (t, "audition_sample", R"({"name": "loop_swung_90"})");
            expect (r.ok, r.message);
            expectEquals (r.data["name"].toString(), juce::String ("loop_swung_90"));
            expect ((double) r.data["seconds"] > 1.0, "a loop is longer than a second");
            expect (twoDecimals ((double) r.data["seconds"]), "audition_sample answers seconds rounded to two decimals");
            expectWithinAbsoluteError ((double) r.data["seconds"], p.getEngine().auditionSeconds ("loop_swung_90"), 0.01);
            blocks (p, 2);
            expect (p.getEngine().isAuditioning(), "the preview is sounding after the next audio block");

            const auto kit = callToolLater (t, "audition_sample", R"({"name": "kick_deep"})");
            expect (kit.ok && kit.data["name"].toString() == "kick_deep", "a different name switches to it");
        }

        beginTest ("audition_sample: the same name stops, and so does null");
        {
            SixteenProcessor p;
            p.prepareToPlay (48000.0, 512);
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());

            expect (callToolLater (t, "audition_sample", R"({"name": "loop_perc_128"})").ok);
            blocks (p, 2);
            expect (p.getEngine().isAuditioning());

            const auto stop = callToolLater (t, "audition_sample", R"({"name": "loop_perc_128"})");
            expect (stop.ok && (bool) stop.data["stopped"], "the playing name answers { stopped: true }");
            blocks (p, 4);
            expect (! p.getEngine().isAuditioning(), "faded out and stopped");

            expect (callToolLater (t, "audition_sample", R"({"name": "loop_perc_128"})").data["name"].toString() == "loop_perc_128",
                    "after a stop the same name plays again");
            const auto none = callToolLater (t, "audition_sample", R"({"name": null})");
            expect (none.ok && (bool) none.data["stopped"], "null stops");
            blocks (p, 4);
            expect (! p.getEngine().isAuditioning());
            expect (callToolLater (t, "audition_sample", R"({"name": null})").ok, "null with nothing playing is not an error");
        }

        beginTest ("audition_sample: a sound that has ended plays again when its name is clicked again");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());
            expect (callToolLater (t, "audition_sample", R"({"name": "hat_closed"})").ok);
            juce::Thread::sleep ((int) (p.getEngine().auditionSeconds ("hat_closed") * 1000.0) + 100);
            const auto again = callToolLater (t, "audition_sample", R"({"name": "hat_closed"})");
            expect (again.ok && ! again.data.hasProperty ("stopped"), "it plays, not stops");
        }

        beginTest ("a stop that lands between the staleness check and the decode leaves nothing auditioning");
        {
            SixteenProcessor p;
            p.prepareToPlay (48000.0, 512);
            auto host = p.toolSampleHost();
            // The seam: SixteenProcessor::auditionTestHook runs on the loader thread between the job's check and Engine::audition.
            p.auditionTestHook = [&host] { host.stopAudition(); };
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, host);

            expect (callToolLater (t, "audition_sample", R"({"name": "loop_swung_90"})").ok, "the job ran and answered");
            blocks (p, 6);
            expect (! p.getEngine().isAuditioning(), "the sound the stop raced with is silenced");
        }

        beginTest ("a stale audition job skips its decode and answers stopped");
        {
            juce::WaitableEvent entered, release;
            std::atomic<bool> first { true };
            SixteenProcessor p;
            p.prepareToPlay (48000.0, 512);
            p.auditionTestHook = [&] { if (first.exchange (false)) { entered.signal(); release.wait (5000); } };
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());

            std::atomic<int> answered { 0 };
            std::vector<lang::ToolResult> got (2);
            t.call ("audition_sample", juce::JSON::parse (R"({"name": "loop_swung_90"})"), [&] (lang::ToolResult r) { got[0] = std::move (r); ++answered; });
            expect (entered.wait (5000), "the first job reached the gap");
            t.call ("audition_sample", juce::JSON::parse (R"({"name": "loop_perc_128"})"), [&] (lang::ToolResult r) { got[1] = std::move (r); ++answered; });
            const auto stop = callTool (t, "audition_sample", R"({"name": null})");
            expect (stop.ok && (bool) stop.data["stopped"], "the stop answers at once");
            release.signal();
            formtest::fmWaitFor ([&] { return answered.load() == 2; }, 5000);

            for (const auto& r : got)
                expect (r.ok && (bool) r.data["stopped"], "a superseded audition answers { stopped: true }");

            blocks (p, 6);
            expect (! p.getEngine().isAuditioning(), "neither sounded");
        }

        beginTest ("audition_sample: an unknown name is a tool-error");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());

            for (const char* bad : { R"({"name": "no_such_sound"})", R"({})", R"({"name": 3})", R"({"name": "kick_deep", "pad": 1})" })
            {
                const auto r = callToolLater (t, "audition_sample", bad);
                expect (! r.ok && r.code == "tool-error", juce::String (bad) + " is refused");
            }

            sixteen::SixteenTools none ([] (int, int) { return true; }, kitManifest());
            const auto r = callToolLater (none, "audition_sample", R"({"name": "kick_deep"})");
            expect (! r.ok && r.code == "tool-error", "a host that cannot audition refuses");
        }

        beginTest ("the preamble's samples example: a sortable Table, a Play Button per row, nothing runs on load");
        {
            std::vector<juce::String> played;
            sixteen::SampleHost host;
            host.audition = [&played] (const juce::String& name, std::function<void (sixteen::SampleAudition)> done)
            {
                played.push_back (name);
                done ({ true, {}, 1.0 });
            };
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, host);
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            audio::WaveformServices waves;
            audio::registerWaveform (registry, waves);
            render::Panel panel { registry, {}, t };
            panel.setSize (900, 1200);
            panel.push (sixteenSamplesProgram());
            panel.end();
            panel.flushForTesting();
            formtest::fmPump();
            panel.flushForTesting();

            expect (panel.diagnostics().empty(), "no diagnostics: " + problems (panel.diagnostics()));
            expect (played.empty(), "a Mutation runs only from a click");

            std::vector<juce::Button*> buttons;
            std::function<void (juce::Component*)> collect = [&] (juce::Component* c)
            {
                for (auto* child : c->getChildren())
                {
                    if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->getButtonText() == "Play")
                        buttons.push_back (b);

                    collect (child);
                }
            };
            collect (panel.reconciler().find ("table"));
            expectEquals ((int) buttons.size(), 10, "a Play Button on each row of the Table's first page (10 rows a page)");

            if (! buttons.empty())
            {
                buttons.front()->triggerClick();
                formtest::fmWaitFor ([&] { return ! played.empty(); }, 3000);
                expectEquals ((int) played.size(), 1);
                bool known = false;
                const auto manifest = kitManifest();

                for (const auto& f : *manifest["files"].getArray())
                    known = known || (! played.empty() && f["name"].toString() == played[0]);

                expect (known, "the row's own name reached audition_sample: " + (played.empty() ? juce::String() : played[0]));
            }
        }

        beginTest ("every list_samples row auditions, loops included");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());
            int heard = 0;
            const auto manifest = kitManifest();

            for (const auto& f : *manifest["files"].getArray())
            {
                const auto r = callToolLater (t, "audition_sample", "{\"name\": \"" + f["name"].toString() + "\"}");
                expect (r.ok && ! r.data.hasProperty ("stopped"), f["name"].toString() + " plays");
                ++heard;
            }

            expectEquals (heard, 19);
        }
    }

    /** S3: `load_sample` on the loader thread, the cap's refusal with its numbers, and P12 through the tool. */
    void loadSample()
    {
        beginTest ("load_sample loads off the message thread");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, p.toolSampleHost());
            auto got = std::make_shared<lang::ToolResult>();
            auto answered = std::make_shared<bool> (false);
            t.call ("load_sample", juce::JSON::parse (R"({"pad": 5, "name": "crash"})"),
                    [got, answered] (lang::ToolResult r) { *got = std::move (r); *answered = true; });
            expect (! *answered, "the call returns before the sample is in: nothing is decoded on this thread");

            // The message thread is not pumped here, so only the loader thread can finish the load.
            const auto deadline = juce::Time::getMillisecondCounterHiRes() + 5000.0;
            const auto loaded = [&]
            {
                const auto* b = p.getEngine().samples().current (4);
                return b != nullptr && b->name == "crash";
            };

            while (! loaded() && juce::Time::getMillisecondCounterHiRes() < deadline)
                juce::Thread::sleep (5);

            expect (loaded(), "pad 5 now holds crash, swapped in by the loader thread");
            expect (! *answered, "and the answer still waits for the message thread");
            expect (formtest::fmWaitFor ([&] { return *answered; }, 5000), "the answer arrives on the message loop");
            expect (got->ok, got->message);
            expectEquals ((int) got->data["pad"], 5);
            expectEquals (got->data["name"].toString(), juce::String ("crash"));
            expectWithinAbsoluteError ((double) got->data["seconds"], 1.7, 1.0e-6);
            expect (twoDecimals ((double) got->data["seconds"]), "load_sample answers seconds rounded to two decimals");
            expectEquals (p.getEngine().padSampleRef (4).value, juce::String ("crash"), "the pad's source is saved with the project");
        }

        beginTest ("cap refuses past 26 s with the numbers");
        {
            P12Sounds sounds;
            SixteenProcessor p (sounds.lookup());
            sixteen::SixteenTools t ([] (int, int) { return true; }, P12Sounds::manifest(), {}, p.toolSampleHost());
            switchOn (p, "pads_cap");
            expect (formtest::fmWaitFor ([&] { return p.getEngine().samples().isCapEnabled(); }, 3000), "the limit is on");

            expect (callToolLater (t, "load_sample", R"({"pad": 1, "name": "p12_long"})").ok, "25.9 s fits");
            const auto refused = callToolLater (t, "load_sample", R"({"pad": 2, "name": "p12_short"})");
            expect (! refused.ok && refused.code == "tool-error", "0.2 s more does not");
            expect (refused.message.isNotEmpty() && ! refused.message.contains ("/") && ! refused.message.contains ("\\"), "plain, path-free: " + refused.message);
            expectWithinAbsoluteError ((double) refused.data["neededSeconds"], 0.2, 1.0e-9);
            expectWithinAbsoluteError ((double) refused.data["remainingSeconds"], 0.1, 0.05);
            expect (p.getEngine().samples().current (1) == nullptr, "nothing was loaded onto pad 2");

            // remainingSeconds is max (0, 26 - used) whatever the reason.
            for (const auto* bad : { R"({"pad": 3, "name": "nope"})", R"({"pad": 17, "name": "p12_short"})", R"({"pad": 3})",
                                     R"({"pad": 3, "name": "p12_short", "gain": 1})" })
            {
                const auto r = callToolLater (t, "load_sample", bad);
                expect (! r.ok && r.code == "tool-error" && r.message.isNotEmpty() && ! r.message.contains ("/"), juce::String ("tool-error for ") + bad);
                expectWithinAbsoluteError ((double) r.data["remainingSeconds"], 0.1, 0.05, juce::String ("remaining for ") + bad);
            }

            sixteen::SixteenTools none ([] (int, int) { return true; }, P12Sounds::manifest());
            const auto r = callToolLater (none, "load_sample", R"({"pad": 1, "name": "p12_short"})");
            expect (! r.ok && r.code == "tool-error", "a host with no loader refuses");
        }

        beginTest ("P12 through load_sample");
        {
            P12Sounds sounds;
            SixteenProcessor p (sounds.lookup());
            sixteen::SixteenTools t ([] (int, int) { return true; }, P12Sounds::manifest(), {}, p.toolSampleHost());
            switchOn (p, "pads_cap");
            expect (formtest::fmWaitFor ([&] { return p.getEngine().samples().isCapEnabled(); }, 3000), "the limit is on");

            // Panel and bridge, as the editor has them: the counter is read from the program's own state.
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            render::Panel panel { registry, {}, t };
            audio::ParameterBridge bridge { p, panel };
            bridge.addReadOnly (sixteen::sampleSecondsNames());

            expect (callToolLater (t, "load_sample", R"({"pad": 1, "name": "p12_long"})").ok);
            const auto refused = callToolLater (t, "load_sample", R"({"pad": 2, "name": "p12_short"})");
            sixteen::publishSampleSeconds (bridge, p.sampleSecondsUsed());
            panel.flushForTesting();
            formtest::fmPump();

            const auto left = (double) panel.runtime().store().get ("$pads_seconds_left");
            logMessage ("P12 through load_sample: refused = " + juce::String (refused.ok ? "no" : "yes") + ", remainingSeconds = "
                        + juce::String ((double) refused.data["remainingSeconds"], 4) + " s, $pads_seconds_left = " + juce::String (left, 4) + " s");
            expect (! refused.ok, "refused");
            expectWithinAbsoluteError ((double) refused.data["remainingSeconds"], 0.1, 0.05, "tool result: 0.1 +- 0.05 s");
            expectWithinAbsoluteError (left, 0.1, 0.05, "$pads_seconds_left: 0.1 +- 0.05 s");
        }
    }

    void tools()
    {
        beginTest ("trigger_pad posts on and off");
        {
            std::vector<std::pair<int, int>> posted;
            sixteen::SixteenTools t ([&] (int note, int velocity) { posted.push_back ({ note, velocity }); return true; }, kitManifest());
            expectEquals (t.toolNames().joinIntoString (","), juce::String ("list_samples,trigger_pad,set_pattern,load_sample,audition_sample,list_modules,list_parameters,list_devices,add_device,set_effect,move_device,remove_device,capture_loudness"));

            const auto hit = callTool (t, "trigger_pad", "{\"pad\": 3, \"velocity\": 90}");
            expect (hit.ok, hit.message);
            expect (posted == std::vector<std::pair<int, int>> { { 38, 90 }, { 38, 0 } }, "note-on 38 at 90, then its note-off");
            expect ((int) hit.data["pad"] == 3 && (int) hit.data["velocity"] == 90, "answers { pad, velocity }");

            posted.clear();
            const auto plain = callTool (t, "trigger_pad", "{\"pad\": 16}");
            expect (plain.ok && posted == std::vector<std::pair<int, int>> { { 51, 100 }, { 51, 0 } }, "velocity defaults to 100");

            posted.clear();

            for (const auto* bad : { "{\"pad\": 0}", "{\"pad\": 3, \"velocity\": 200}", "{}", "{\"pad\": 2.5}", "{\"pad\": \"3\"}",
                                     "{\"pad\": 3, \"velocity\": 0}", "{\"pad\": 3, \"gate\": 1}" })
            {
                const auto r = callTool (t, "trigger_pad", bad);
                expect (! r.ok && r.code == "tool-error" && r.message.isNotEmpty(), juce::String ("tool-error for ") + bad);
            }

            expect (posted.empty(), "bad input posts nothing");

            sixteen::SixteenTools full ([] (int, int) { return false; }, kitManifest());
            const auto refused = callTool (full, "trigger_pad", "{\"pad\": 1}");
            expect (! refused.ok && refused.code == "tool-error", "a full note inbox is a tool error");
        }

        beginTest ("set_pattern writes the pattern");
        {
            int seenPad = 0;
            std::array<int, 16> seen {};
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(),
                                     [&] (int pad, const std::array<int, 16>& v) { seenPad = pad; seen = v; return true; });

            const auto ok = callTool (t, "set_pattern", "{\"pad\": 3, \"steps\": [0,0,0,0,112,0,0,0,0,0,0,0,112,0,0,127]}");
            expect (ok.ok, ok.message);
            expectEquals (seenPad, 3);
            expectEquals (seen[4], 112);
            expectEquals (seen[15], 127);
            expectEquals (seen[0], 0);
            expect ((int) ok.data["pad"] == 3 && (int) ok.data["steps"] == 3, "answers { pad, steps: the count on }");

            const auto bools = callTool (t, "set_pattern", "{\"pad\": 1, \"steps\": [true,false,true,false,true,false,true,false,true,false,true,false,true,false,true,false]}");
            expect (bools.ok && (int) bools.data["steps"] == 8 && seen[0] == 100 && seen[1] == 0, "true plays at 100, false is off");

            for (const auto* bad : { "{\"pad\": 0, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}",
                                     "{\"pad\": 17, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}",
                                     "{\"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}",
                                     "{\"pad\": 1}",
                                     "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,128]}",
                                     "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1]}",
                                     "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,\"x\"]}",
                                     "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1.5]}",
                                     "{\"pad\": 1, \"steps\": \"x\"}",
                                     "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0], \"swing\": 1}" })
            {
                const auto r = callTool (t, "set_pattern", bad);
                expect (! r.ok && r.code == "tool-error" && r.message.isNotEmpty() && ! r.message.contains ("/"), juce::String ("tool-error for ") + bad);
            }

            sixteen::SixteenTools none ([] (int, int) { return true; }, kitManifest());
            const auto refused = callTool (none, "set_pattern", "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}");
            expect (! refused.ok && refused.code == "tool-error", "a host with no sequencer is a tool error");
        }

        beginTest ("set_pattern refuses 15 steps");
        {
            bool called = false;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(),
                                     [&] (int, const std::array<int, 16>&) { called = true; return true; });
            const auto r = callTool (t, "set_pattern", "{\"pad\": 1, \"steps\": [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}");
            expect (! r.ok && r.code == "tool-error" && r.message.isNotEmpty(), "15 steps is a tool error");
            expect (! called, "and nothing is written");
        }

        beginTest ("list_samples rounds lengths to two decimals");
        {
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest());
            const auto r = callTool (t, "list_samples", "{}");
            expect (r.ok, r.message);
            bool found = false;

            if (const auto* list = r.data.getArray())
                for (const auto& row : *list)
                    if (row["name"].toString() == "loop_swung_90")
                    {
                        found = true;
                        expectEquals ((double) row["seconds"], 5.33, "5.3333 shows as 5.33");
                    }

            expect (found, "loop_swung_90 is in the library");
        }

        beginTest ("the prompt tells a follow-up to keep every top-level child of root");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            const auto prompt = sixteenSystemPrompt (registry, kitManifest());
            expect (sixteenSamplesProgram().contains ("root = Stack([sortBy, table, wave])"), "the program for a first request still has its root");
            expect (prompt.contains ("list every top-level child root already has, in the same order"), "the keep-every-child rule");
            expect (prompt.contains ("only when the person asks you to remove it"), "removal only on request");
            expect (prompt.contains ("unless the person asks to move, replace or remove one"), "the order rule allows move, replace and remove");
            expect (prompt.contains ("On a follow-up they are added below what is already there"), "samples guidance adds below");
            expect (! prompt.contains ("root = Stack([sortBy"), "no copyable samples root that would wipe the panel");
        }

        beginTest ("list_samples lists the kit");
        {
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest());
            const auto r = callTool (t, "list_samples", "{}");
            expect (r.ok, r.message);
            const auto* list = r.data.getArray();
            expect (list != nullptr && list->size() == 19, "19 entries");

            if (list != nullptr && list->size() == 19)
            {
                const auto& first = list->getReference (0);
                expectEquals (first["name"].toString(), juce::String ("kick_deep"));
                expectEquals ((double) first["seconds"], 0.65);
                expect (first["tempo"].isVoid() && first["key"].isVoid(), "no tempo or key: null");
                expectEquals (first.getDynamicObject()->getProperties().size(), 4, "name, seconds, tempo, key only");
                expectEquals ((int) list->getReference (16)["tempo"], 120, "the first loop has its tempo");
                expectEquals (list->getReference (9)["key"].toString(), juce::String ("G2"), "tom_low has its key");
            }

            const auto extra = callTool (t, "list_samples", "{\"all\": true}");
            expect (! extra.ok && extra.code == "tool-error", "list_samples takes no arguments");
        }
    }

    void replay()
    {
        beginTest ("replay builds sixteen pads");
        {
            Rig r (theFixture());
            r.controller->setMode (RequestController::Mode::replay);
            r.controller->build ("  give me SIXTEEN pads with a drum kit ");
            expect (r.waitForEnd(), "the replay ended");
            expect (! r.statuses.empty() && r.statuses.front().kind == Kind::streaming && r.statuses.front().message == "Streaming",
                    "starts as Streaming");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done && r.statuses.back().message == "Done", "ends Done");

            bool counted = false;

            for (const auto& s : r.statuses)
                counted = counted || (s.kind == Kind::streaming && s.message == "Streaming, " + juce::String (s.padsShown) + " of 16 pads" && s.padsShown > 0);

            expect (counted, "the strip counts pads while they stream in");
            expectEquals (r.pads(), 16);
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (r.processor.panelSource().contains ("p16 = Pad(16)"), "the replayed panel is the saved panel");
            expect (r.saved().isEmpty(), "a replay writes no recording");
        }

        // The real reply in recordings/, through the lookup the app uses (embedded by apps/sixteen/CMakeLists.txt).
        beginTest ("the committed recording replays");
        {
            const juce::String request ("Give me sixteen pads with a drum kit");
            const auto recording = sixteen::findRecording (request);
            expect (recording.has_value(), "recordings/01-sixteen-pads.openui.txt is embedded and found");
            expect (recording.has_value() && recording->library == "sixteen@0.7.0",
                    "ruling P1: a recording tagged with an older sixteen version is still found and replayed");

            if (recording.has_value())
            {
                const auto& context = recording->context;
                const auto liveMs = (double) context["totalMs"] - (double) context["firstTextMs"];
                const auto liveRate = recording->content.length() * 1000.0 / liveMs;   // 314 parsed chars (315 in the file)
                expect (std::abs (RequestController::replayCharsPerSecond - liveRate) <= liveRate * 0.01,
                        "replay paces within 1% of the rate the live reply streamed: " + juce::String (liveRate, 1)
                            + " chars/s live, " + juce::String (RequestController::replayCharsPerSecond, 1) + " in replay");
            }

            LoopbackServer network (claudeReply (padsProgram()));   // Live is available, so replay must not use it
            Rig r (sixteen::findRecording);
            r.controller->setTransportConfig (configFor (network));
            r.controller->setMode (RequestController::Mode::replay);
            r.controller->build (request);
            expect (r.waitForEnd(), "the replay ended");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done && r.statuses.back().message == "Done",
                    "Done: " + (r.statuses.empty() ? juce::String() : r.statuses.back().message));
            expectEquals (r.pads(), 16);
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (network.lastRequest().empty(), "no network: nothing connected to the transport");
            expect (r.saved().isEmpty(), "a replay writes no recording");
        }

        beginTest ("no recording for this request");
        {
            Rig r (theFixture());
            r.controller->setMode (RequestController::Mode::replay);
            r.controller->restore (fixture());
            r.waitForEnd (100);
            const auto before = r.program();
            r.statuses.clear();
            r.controller->build ("hello");
            formtest::fmPump (100);
            expect (r.statuses.size() == 1 && r.statuses[0].kind == Kind::error && r.statuses[0].message == "No recording for this request.",
                    "one error status with the exact text");
            expectEquals (r.program(), before, "the panel is unchanged");
            expectEquals (r.pads(), 16);
        }

        beginTest ("restore shows a saved panel");
        {
            Rig r;
            r.controller->restore (fixture());
            formtest::fmPump();
            expectEquals (r.pads(), 16);
            expect (r.statuses.size() == 1 && r.statuses[0].kind == Kind::restored && r.statuses[0].message == "Restored", "Restored");
        }
    }

    void live()
    {
        beginTest ("empty request sends nothing and says why");
        {
            LoopbackServer server (claudeReply (padsProgram()));
            Rig r;
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("  ");
            r.controller->build ("");
            formtest::fmPump (300);
            expect (r.statuses.size() == 2, "one status per empty build");
            expect (r.statuses[0].kind == Kind::idle && r.statuses[0].message == "Type a request first, or use the suggestion.", "the strip says why");
            expect (r.statuses[1].kind == Kind::idle && r.statuses[1].message == r.statuses[0].message, "the same for an empty string");
            expect (server.lastRequest().empty(), "the server saw no request");
        }

        beginTest ("empty Build during a running reply leaves the streaming status");
        {
            LoopbackServer slow ({ { 0, delta ("root = Stack([p1])\n") }, { 800, delta ("p1 = Pad(1)\n") }, { 0, stop() } });
            Rig r;
            r.controller->setTransportConfig (configFor (slow));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("one");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::streaming, "streaming");
            const auto before = r.statuses.size();
            r.controller->build ("   ");
            expectEquals ((int) r.statuses.size(), (int) before, "no status for an empty Build while a reply runs");
            expect (r.statuses.back().kind == Kind::streaming, "the status is still streaming");
            expect (r.waitForEnd(), "the reply was not cancelled");
            expect (r.statuses.back().kind == Kind::done, "and it ends Done");

            for (auto& st : r.statuses)
                expect (st.kind != Kind::idle, "never Idle: " + st.message);
        }

        beginTest ("live without a key says why");
        {
            Rig r;
            expect (! r.controller->liveAvailable());
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("pads");
            expect (r.statuses.size() == 1 && r.statuses[0].kind == Kind::error
                        && r.statuses[0].message == "No key set. Set SIXTEEN_API_KEY and restart Sixteen.", "the plain reason");
        }

        beginTest ("live builds through the stream client");
        {
            LoopbackServer server (claudeReply (padsProgram()));
            Rig r;
            r.controller->setTransportConfig (configFor (server));
            expect (r.controller->liveAvailable());
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("Give me sixteen pads with a drum kit");
            expect (r.waitForEnd(), "the reply ended");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done, "Done: " + (r.statuses.empty() ? juce::String() : r.statuses.back().message));
            expectEquals (r.pads(), 16);
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (juce::String (server.lastRequest()).contains ("Give me sixteen pads with a drum kit"), "the request was sent");
            expect (juce::String (server.lastRequest()).contains ("SYS"), "with the system prompt");

            const auto files = r.saved();
            expectEquals (files.size(), 1, "one recording saved");

            if (files.size() == 1)
            {
                const auto text = files[0].loadFileAsString();
                expectEquals (r.processor.panelSource(), text, "the panel source is the saved recording");
                expect (! text.contains ("test-key"), "the key is never saved");
                const auto stored = transport::parseStoredMessage (text);
                expect (stored.ended, "it has its end line");
                expectEquals (stored.content, padsProgram());
                expectEquals (stored.library, juce::String ("sixteen@0.8.0"));
                const auto& context = stored.context;
                expectEquals (context["request"].toString(), juce::String ("Give me sixteen pads with a drum kit"));
                expectEquals (context["model"].toString(), juce::String ("test-model"));
                expect (context["firstTextMs"].isInt() && context["totalMs"].isInt() && (int) context["totalMs"] >= (int) context["firstTextMs"],
                        "first-text and total times in ms");
                expectEquals (context.getDynamicObject() != nullptr ? context.getDynamicObject()->getProperties().size() : 0, 4,
                              "request, model, firstTextMs, totalMs and nothing else");
            }
        }

        beginTest ("a reply that cannot be saved says so");
        {
            LoopbackServer server (claudeReply (padsProgram()));
            Rig r;
            const auto blocker = r.folder.getChildFile ("not-a-folder");
            expect (blocker.replaceWithText ("x"), "a regular file to block the folder");
            r.controller->setRecordingsFolder (blocker.getChildFile ("recordings"));   // under a file: cannot be created
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("Give me sixteen pads with a drum kit");
            expect (r.waitForEnd(), "the reply ended");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done, "still done");
            expectEquals (r.statuses.empty() ? juce::String() : r.statuses.back().message,
                          juce::String ("Done. The reply was not saved: could not create the recordings folder"));
            expectEquals (r.pads(), 16, "the panel itself is fine");
            expect (transport::parseStoredMessage (r.processor.panelSource()).content == padsProgram(), "the panel source is still kept");
        }

        beginTest ("a new request cancels the old one");
        {
            // The first reply sends its start, then holds the connection and sends more much later.
            LoopbackServer slow ({ { 0, delta ("root = Stack([t, u])\nt = Text(\"first\")\n") }, { 1500, delta ("u = Text(\"late\")\n") },
                                   { 0, stop() } });
            LoopbackServer quick (claudeReply (padsProgram()));
            Rig r;
            r.controller->setMode (RequestController::Mode::live);
            r.controller->setTransportConfig (configFor (slow));
            r.controller->build ("one");
            expect (formtest::fmWaitFor ([&] { return r.program().contains ("first"); }), "the first reply started");
            r.controller->setTransportConfig (configFor (quick));
            r.controller->build ("two");
            expect (r.waitForEnd(), "the second reply ended");
            formtest::fmPump (2000);   // past the moment the first server sends its late text
            r.panel.flushForTesting();
            expect (! r.program().contains ("first") && ! r.program().contains ("late"), "only the second program: " + r.program());
            expectEquals (r.pads(), 16);
            int done = 0;

            for (const auto& s : r.statuses)
            {
                done += s.kind == Kind::done ? 1 : 0;
                expect (s.kind != Kind::error, "no error: " + s.message);
            }

            expectEquals (done, 1, "one Done, for the second");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done, "Done is the last status");
        }

        beginTest ("fenced reply renders");
        {
            LoopbackServer server (claudeReply ("Here is a drum kit, one pad per sound.\n\n```openui\n" + padsProgram()
                                                + "\n```\n\nHit any pad to hear it.\n"));
            Rig r;
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("Give me sixteen pads with a drum kit");
            expect (r.waitForEnd(), "the reply ended");
            expect (! r.statuses.empty() && r.statuses.back().kind == Kind::done, "Done");
            expectEquals (r.pads(), 16);
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
        }

        beginTest ("controller destroyed mid-stream");
        {
            LoopbackServer server ({ { 0, delta ("root = PadGrid([p1, p2])\np1 = Pad(1)\n") }, { 300, delta ("p2 = Pad(2)\n") }, { 0, stop() } });
            Rig r;
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("pads");
            expect (formtest::fmWaitFor ([&] { return r.program().contains ("p1"); }), "the first text arrived");
            const auto seen = r.statuses.size();
            r.controller.reset();
            formtest::fmPump (500);
            r.panel.flushForTesting();
            expectEquals ((int) r.statuses.size(), (int) seen, "no callback after the controller is gone");
            expect (! r.program().contains ("p2 = Pad"), "no text after the controller is gone: " + r.program());
        }
    }

    void followUps()
    {
        beginTest ("a follow-up request sends the current program");
        {
            LoopbackServer server (claudeReply ("swing = TextContent(\"Swing\")\nroot = Stack([p1, p2, swing])\n"));
            Rig r;
            r.panel.push (twoPads);
            r.panel.end();
            r.panel.flushForTesting();
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("add a swing label");
            expect (r.waitForEnd(), "the reply ended");
            const auto sent = sentUserText (server);
            expect (sent.contains ("add a swing label"), "the request is sent");
            expect (sent.contains (twoPads), "with the exact current program: " + sent);
            expect (sent.indexOfIgnoreCase ("add a swing label") < sent.indexOf (twoPads), "the request comes first");

            LoopbackServer none (claudeReply (padsProgram()));   // with nothing shown, the request goes alone
            Rig fresh;
            fresh.controller->setTransportConfig (configFor (none));
            fresh.controller->setMode (RequestController::Mode::live);
            fresh.controller->build ("pads");
            expect (fresh.waitForEnd(), "the fresh reply ended");
            expectEquals (sentUserText (none), juce::String ("pads"), "no program, no extra text");
        }

        beginTest ("a follow-up merges by statement name");
        {
            LoopbackServer server (claudeReply ("swing = TextContent(\"Swing\")\nroot = Stack([p1, p2, swing])\n"));
            Rig r;
            r.panel.push (twoPads);
            r.panel.end();
            r.panel.flushForTesting();
            // ponytail: Knob arrives in Task 3, so the swing statement is a TextContent; the -6 dB goes in through the host side.
            const auto level = r.setHost ("pad1_level", -6.0f);
            expect (std::abs (level + 6.0f) < 0.5f, "pad1_level holds about -6 dB: " + juce::String (level));
            auto* before = firstPad (r.panel);
            expect (before != nullptr, "a pad is shown");
            r.controller->setTransportConfig (configFor (server));
            r.controller->setMode (RequestController::Mode::live);
            r.controller->build ("add a swing label");
            expect (r.waitForEnd(), "the reply ended");
            expect (r.statuses.back().kind == Kind::done, "Done: " + r.statuses.back().message);
            expect (firstPad (r.panel) == before, "p1 is the same component");
            expectEquals (r.pads(), 2);
            expect (std::abs ((double) r.panel.runtime().store().get ("$pad1_level") - level) < 1.0e-3, "$pad1_level survived the merge");
            expect (std::abs (r.hostValue ("pad1_level") - level) < 1.0e-3, "the parameter survived the merge");
            const auto saved = transport::parseStoredMessage (r.processor.panelSource()).content;
            expect (saved.contains ("p1 = Pad(1)") && saved.contains ("swing = TextContent"), "the saved source is the merged program: " + saved);
            expectEquals (saved, r.program());
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            const auto files = r.saved();
            expectEquals (files.size(), 1, "the reply itself is the recording");
            expect (files.size() == 1 && ! transport::parseStoredMessage (files[0].loadFileAsString()).content.contains ("p1 = Pad"),
                    "the recording holds the patch only");
        }

        beginTest ("a follow-up during a stream merges into the last complete program");
        {
            LoopbackServer slow ({ { 0, delta ("partial = TextContent(\"partial\")\nroot = Stack([p1, p2, partial])\n") }, { 1500, delta ("x = Text(\"late\")\n") },
                                   { 0, stop() } });
            LoopbackServer quick (claudeReply ("swing = TextContent(\"Swing\")\nroot = Stack([p1, p2, swing])\n"));
            Rig r;
            r.panel.push (twoPads);
            r.panel.end();
            r.panel.flushForTesting();
            const auto level = r.setHost ("pad1_level", -6.0f);
            r.controller->setMode (RequestController::Mode::live);
            r.controller->setTransportConfig (configFor (slow));
            r.controller->build ("one");
            expect (formtest::fmWaitFor ([&] { return r.program().contains ("partial"); }), "the first patch started");
            r.controller->setTransportConfig (configFor (quick));
            r.controller->build ("two");
            expect (r.waitForEnd(), "the second reply ended");
            formtest::fmPump (2000);
            r.panel.flushForTesting();
            const auto sent = sentUserText (quick);
            expect (sent.contains (twoPads) && ! sent.contains ("partial"), "the second request carries the last complete program: " + sent);
            expect (! r.program().contains ("partial") && ! r.program().contains ("late"), "the half patch is gone: " + r.program());
            expect (r.program().contains ("swing = TextContent") && r.program().contains ("p1 = Pad(1)"), "the second patch merged: " + r.program());
            expectEquals (r.pads(), 2);
            expect (std::abs ((double) r.panel.runtime().store().get ("$pad1_level") - level) < 1.0e-3, "$pad1_level survived the abandon and the merge");
            expect (std::abs (r.hostValue ("pad1_level") - level) < 1.0e-3, "the parameter did too");
        }

        beginTest ("cancel and a stream error during a patch return to the last complete program");
        {
            const juce::String half ("partial = TextContent(\"partial\")\nroot = Stack([p1, p2, partial])\n");
            LoopbackServer slow ({ { 0, delta (half) }, { 3000, delta ("x = Text(\"late\")\n") }, { 0, stop() } });
            LoopbackServer failing ({ { 0, delta (half) }, { 100, sse ("error", "{\"type\":\"error\",\"error\":{\"message\":\"busy\"}}") } });
            Rig r;
            r.panel.push (twoPads);
            r.panel.end();
            r.panel.flushForTesting();
            const auto level = r.setHost ("pad1_level", -6.0f);
            r.controller->setMode (RequestController::Mode::live);

            r.controller->setTransportConfig (configFor (slow));
            r.controller->build ("one");
            expect (formtest::fmWaitFor ([&] { return r.program().contains ("partial"); }), "the patch started");
            r.controller->cancel();
            formtest::fmPump (100);
            r.panel.flushForTesting();
            expectEquals (r.program(), twoPads, "cancel: the last complete program");
            expect (r.statuses.back().kind == Kind::idle, "cancel: Idle");
            expect (std::abs ((double) r.panel.runtime().store().get ("$pad1_level") - level) < 1.0e-3, "cancel: $pad1_level kept");

            r.controller->setTransportConfig (configFor (failing));
            r.controller->build ("two");
            expect (r.waitForEnd(), "the failing reply ended");
            expect (r.statuses.back().kind == Kind::error, "error: reported: " + r.statuses.back().message);
            expectEquals (r.program(), twoPads, "error: the last complete program");
            expect (std::abs ((double) r.panel.runtime().store().get ("$pad1_level") - level) < 1.0e-3, "error: $pad1_level kept");
            expectEquals (r.pads(), 2);
        }

        beginTest ("replay of a follow-up recording merges");
        {
            Rig r ([] (const juce::String& request) { return sixteen::findRecordingIn ({ followUpFixture() }, request); });
            r.panel.push (twoPads);
            r.panel.end();
            r.panel.flushForTesting();
            const auto level = r.setHost ("pad1_level", -6.0f);
            auto* before = firstPad (r.panel);
            r.controller->setMode (RequestController::Mode::replay);
            r.controller->build ("Add a swing label");
            expect (r.waitForEnd(), "the replay ended");
            expect (r.statuses.back().kind == Kind::done, "Done: " + r.statuses.back().message);
            expect (firstPad (r.panel) == before, "p1 is the same component");
            expect (std::abs ((double) r.panel.runtime().store().get ("$pad1_level") - level) < 1.0e-3, "the value survived");
            expect (r.program().contains ("p2 = Pad(2)") && r.program().contains ("swing = TextContent"), "merged: " + r.program());
            expectEquals (transport::parseStoredMessage (r.processor.panelSource()).content, r.program(), "the saved source is the merged program");
            expect (r.saved().isEmpty(), "a replay writes no recording");
        }
    }

    /** Task 6L: the groove example over request 1's pads at the editor's default panel size, derived from the editor's own
        constants (SixteenEditor::resized: the window less the status strip, the request bar and the panel padding). */
    void grooveLayout()
    {
        beginTest ("the groove example lays out as the mockup: the grid keeps its width, GROOVE is a column, FILTERS two rows of eight");
        {
            juce::String pads = "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n";

            for (int n = 1; n <= 16; ++n)
                pads << "p" << n << " = Pad(" << n << ")\n";

            Rig r;
            const auto panelWidth = SixteenEditor::initialWidth - 2 * SixteenEditor::panelPadX;
            const auto panelHeight = SixteenEditor::initialHeight - sixteen::ui::StatusStrip::height - sixteen::ui::RequestBar::height
                                     - 2 * SixteenEditor::panelPadY;
            r.panel.setSize (panelWidth, panelHeight);
            r.panel.push (pads + sixteenGrooveProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();

            const auto find = [&] (const juce::String& name) { return r.panel.reconciler().find (name); };
            auto* grid = find ("grid");
            auto* card = find ("grooveCard");
            auto* side = find ("side");
            auto* swing = dynamic_cast<render::RenderedComponent*> (find ("swing"));
            auto* play = dynamic_cast<render::RenderedComponent*> (find ("play"));
            auto* groove = dynamic_cast<render::RenderedComponent*> (find ("groove"));
            expect (grid != nullptr && card != nullptr && side != nullptr && swing != nullptr && play != nullptr && groove != nullptr, "everything exists");

            if (grid == nullptr || card == nullptr || side == nullptr || swing == nullptr || play == nullptr || groove == nullptr)
                return;

            expectEquals (grid->getWidth(), 452, "the pads keep their width");
            expect (card->getScreenX() >= grid->getScreenBounds().getRight(), "GROOVE is to the right of the grid");

            for (auto* c : { swing, play, groove })
                expectEquals (c->getWidth(), c->getPreferredWidth (card->getWidth()), "natural width");

            expect (swing->getScreenY() < play->getScreenY() && play->getScreenY() < groove->getScreenY(), "Swing, Play, Basic groove top to bottom");
            expect (swing->getScreenBounds().getBottom() <= play->getScreenY(), "Swing ends above Play (screen coordinates)");

            const auto f = [&] (int pad) { return find ("f" + juce::String (pad)); };
            auto* firstTop = f (9);
            auto* firstBottom = f (1);
            expect (firstTop != nullptr && firstBottom != nullptr, "knobs 9 and 1 exist");

            if (firstTop != nullptr && firstBottom != nullptr)
            {
                expect (firstTop->getScreenY() < firstBottom->getScreenY(), "pad 9 starts the top row, pad 1 the bottom");
                expectEquals (firstTop->getScreenX(), firstBottom->getScreenX());

                for (int pad = 1; pad <= 8; ++pad)
                    expect (f (pad) != nullptr && f (pad + 8) != nullptr && f (pad)->getScreenY() == firstBottom->getScreenY()
                                && f (pad + 8)->getScreenY() == firstTop->getScreenY() && f (pad)->getScreenX() == f (pad + 8)->getScreenX(),
                            "knob " + juce::String (pad) + " sits under knob " + juce::String (pad + 8));

                expectEquals (firstTop->getHeight(), firstBottom->getHeight());
            }

            const auto panelTop = r.panel.getScreenY();
            expect (side->getScreenBounds().getBottom() - panelTop <= panelHeight, "the side column fits the default panel height");
            expect (side->getScreenBounds().getRight() - r.panel.getScreenX() <= panelWidth, "and its width");
            logMessage ("side column " + side->getBounds().toString() + ", FILTERS card " + find ("filterCard")->getBounds().toString()
                        + ", knob 1 " + (f (1) != nullptr ? juce::String (f (1)->getWidth()) : juce::String ("?")) + " wide, rows "
                        + (f (9) != nullptr ? juce::String (f (9)->getBounds().toString()) : juce::String ("?")));
        }
    }

    /** Request 5's example over the editor's default panel size (derived from the editor's constants, as grooveLayout does):
        docs/mockups/light/3-synth: Oscillator 1, Oscillator 2 and Filter in one row; Envelope and Output in the next; the
        keyboard across the whole width at the bottom. The Device's header sits above all of it. */
    void synthLayout()
    {
        beginTest ("the synth example lays out as the 3-synth mockup and fits the default panel");
        {
            Rig r;
            const auto panelWidth = SixteenEditor::initialWidth - 2 * SixteenEditor::panelPadX;
            const auto panelHeight = SixteenEditor::initialHeight - sixteen::ui::StatusStrip::height - sixteen::ui::RequestBar::height
                                     - 2 * SixteenEditor::panelPadY;
            r.panel.setSize (panelWidth, panelHeight);
            r.panel.push ("root = Stack([bass])\n" + sixteenSynthProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));

            const auto find = [&] (const juce::String& name) { return r.panel.reconciler().find (name); };
            const auto screen = [&] (const juce::String& name) { auto* c = find (name); return c != nullptr ? c->getScreenBounds() : juce::Rectangle<int>(); };
            const auto panelBounds = r.panel.getScreenBounds();
            const juce::StringArray cards { "osc1", "osc2", "filter", "envelope", "output", "o1Wave", "o2Wave", "filterType" };

            for (const auto& name : cards)
                expect (find (name) != nullptr, name + " exists");

            expect (find ("scope") != nullptr && find ("keys") != nullptr && dynamic_cast<audio::Keyboard*> (find ("keys")) != nullptr
                        && dynamic_cast<audio::Scope*> (find ("scope")) != nullptr, "the Scope and the Keyboard are those components");

            if (find ("osc1") == nullptr || find ("osc2") == nullptr || find ("filter") == nullptr || find ("envelope") == nullptr
                || find ("output") == nullptr || find ("keys") == nullptr)
                return;

            const auto o1 = screen ("osc1"), o2 = screen ("osc2"), flt = screen ("filter"), env = screen ("envelope"), out = screen ("output"), keys = screen ("keys");

            expect (o1.getY() == o2.getY() && o2.getY() == flt.getY(), "Oscillator 1, 2 and Filter share a row");
            expect (o1.getRight() <= o2.getX() && o2.getRight() <= flt.getX(), "left to right, none overlapping");
            expect (env.getY() == out.getY() && env.getRight() <= out.getX(), "Envelope and Output share the next row");
            expect (env.getY() >= o1.getBottom(), "that row is below the first");
            expect (keys.getY() >= env.getBottom() && keys.getY() >= out.getBottom(), "the keyboard is under both rows");
            expectEquals (keys.getWidth(), panelWidth, "the keyboard spans the panel");
            expectEquals (keys.getHeight(), 96, "at the mockup's 96 px");
            for (const auto& pair : std::vector<std::pair<const char*, const char*>> { { "o1Wave", "osc1" }, { "o2Wave", "osc2" }, { "filterType", "filter" } })
                expect (screen (pair.second).contains (screen (pair.first)), juce::String (pair.first) + " sits inside " + pair.second);

            expect (find ("keysTitle") != nullptr && screen ("keysTitle").getBottom() <= keys.getY(), "a KEYS title sits above the keys");

            for (const auto& name : juce::StringArray { "o1Octave", "o1Detune", "o1Level", "o2Octave", "o2Detune", "o2Level", "cutoff", "reso", "attack", "decay", "sustain", "release" })
            {
                auto* knob = dynamic_cast<render::RenderedComponent*> (find (name));
                expect (knob != nullptr, name + " is a Knob");

                if (knob != nullptr)
                    expectEquals (knob->getWidth(), knob->getPreferredWidth (panelWidth), name + " keeps its natural width");
            }

            const auto used = keys.getBottom() - panelBounds.getY();
            expect (used <= panelHeight, "the whole device fits the panel height: " + juce::String (used) + " of " + juce::String (panelHeight));
            expect (std::max ({ o1.getRight(), flt.getRight(), out.getRight(), keys.getRight() }) - panelBounds.getX() <= panelWidth, "and its width");
            logMessage ("synth panel " + juce::String (panelWidth) + " x " + juce::String (panelHeight) + ": osc1 " + o1.translated (-panelBounds.getX(), -panelBounds.getY()).toString()
                        + ", osc2 " + o2.translated (-panelBounds.getX(), -panelBounds.getY()).toString()
                        + ", filter " + flt.translated (-panelBounds.getX(), -panelBounds.getY()).toString()
                        + ", envelope " + env.translated (-panelBounds.getX(), -panelBounds.getY()).toString()
                        + ", output " + out.translated (-panelBounds.getX(), -panelBounds.getY()).toString()
                        + ", keys " + keys.translated (-panelBounds.getX(), -panelBounds.getY()).toString() + ", used height " + juce::String (used));
        }
    }

    static void buttonsUnder (juce::Component* c, std::vector<juce::Button*>& out)
    {
        if (c == nullptr)
            return;

        for (auto* child : c->getChildren())
        {
            if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr)
                out.push_back (b);

            buttonsUnder (child, out);
        }
    }

    /** Moves a choice (or any) parameter by its real value the way a DAW would, without waiting on the store. */
    static void hostSet (SixteenProcessor& p, const juce::String& id, float value)
    {
        for (auto* param : p.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param); ranged != nullptr && ranged->getParameterID() == id)
                ranged->setValueNotifyingHost (ranged->convertTo0to1 (value));
    }

    void load (Rig& r, const juce::String& program)
    {
        r.panel.push (program);
        r.panel.end();
        r.panel.flushForTesting();
        formtest::fmPump();
        r.panel.flushForTesting();
    }

    void patch (Rig& r, const juce::String& program)
    {
        r.panel.applyPatch (program);
        r.panel.flushForTesting();
        formtest::fmPump();
        r.panel.flushForTesting();
        formtest::fmPump();
    }

    /** Request 5's key groups: each choice parameter has a RadioGroup, a pick moves the parameter, a host change moves the pick. */
    void synthControls()
    {
        beginTest ("the synth's waveform and filter-type key groups are bound to their choice parameters, both ways");
        Rig r;
        r.panel.setSize (SixteenEditor::initialWidth - 2 * SixteenEditor::panelPadX, 488);
        load (r, "root = Stack([bass])\n" + sixteenSynthProgram());

        struct Group { const char* statement; const char* parameter; std::vector<juce::String> labels; };
        const std::vector<Group> groups { { "o1Wave", "synth2_osc1_wave", { "Saw", "Square", "Sine" } },
                                          { "o2Wave", "synth2_osc2_wave", { "Saw", "Square", "Sine" } },
                                          { "filterType", "synth2_filter", { "Low-pass", "Band", "High" } } };

        for (const auto& g : groups)
        {
            auto* box = formtest::fmFind<juce::ComboBox> (r.panel.reconciler().find (g.statement));
            expect (box != nullptr, juce::String (g.statement) + " is a choice box");

            if (box == nullptr)
                continue;

            expectEquals (box->getNumItems(), 3, juce::String (g.statement) + " has three choices");

            for (int i = 0; i < 3; ++i)
                expectEquals (box->getItemText (i), g.labels[(size_t) i], juce::String (g.statement) + " choice " + juce::String (i));

            box->setSelectedId (3, juce::sendNotificationSync);   // the last choice
            formtest::fmWaitFor ([&] { return r.hostValue (g.parameter) == 2.0f; }, 3000);
            expectEquals (r.hostValue (g.parameter), 2.0f, juce::String (g.parameter) + " followed the pick");

            hostSet (r.processor, g.parameter, 1.0f);   // a DAW moves it to the middle choice
            formtest::fmWaitFor ([&] { return box->getSelectedId() == 2; }, 3000);
            expect (box->getSelectedId() == 2, juce::String (g.parameter) + ": the control followed the host");
        }
    }

    /** Decision 023: a Device's `settings` are starting values for its own parameters, applied at its first placement only. */
    void startingSettings()
    {
        const auto device = [] (const juce::String& settings)
        {
            return "root = Stack([bass])\nbass = Device(\"synth\", 2, [], null, \"Bass\", " + settings + ")\n";
        };
        const auto near = [this] (float actual, float expected, const juce::String& what) { expectWithinAbsoluteError (actual, expected, std::abs (expected) * 0.01f + 0.01f, what); };

        beginTest ("starting settings: applied at the first placement, in the parameter's own units, and the knob shows them");
        {
            Rig r;
            near (r.hostValue ("synth2_attack"), 5.0f, "the default attack");
            load (r, device ("{attack: 800, osc2_detune: 12, osc2_wave: \"Square\"}"));
            near (r.hostValue ("synth2_attack"), 800.0f, "attack, ms");
            near (r.hostValue ("synth2_osc2_detune"), 12.0f, "detune, cents");
            expectEquals (r.hostValue ("synth2_osc2_wave"), 1.0f, "a choice by its text");
            formtest::fmWaitFor ([&] { return std::abs ((double) r.panel.runtime().store().get ("$synth2_attack") - 800.0) < 8.0; }, 3000);
            near ((float) (double) r.panel.runtime().store().get ("$synth2_attack"), 800.0f, "the store (so every knob) shows it");
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
        }

        beginTest ("starting settings: not re-applied when the Device is unmounted and mounted again");
        {
            Rig r;
            load (r, device ("{attack: 800}"));
            r.setHost ("synth2_attack", 100.0f);
            patch (r, "root = Stack([])\n");
            expect (! r.processor.getEngine().isActive (dspcore::synthId (1)), "the slot went off");
            patch (r, device ("{attack: 800}"));
            expect (r.processor.getEngine().isActive (dspcore::synthId (1)), "and on again");
            near (r.hostValue ("synth2_attack"), 100.0f, "the person's value stands");
        }

        beginTest ("starting settings: not applied on a re-parse or a merge");
        {
            Rig r;
            load (r, device ("{attack: 800}"));
            r.setHost ("synth2_attack", 100.0f);
            patch (r, "bass = Device(\"synth\", 2, [], null, \"Bass\", {attack: 900, osc2_detune: 30})\n");
            near (r.hostValue ("synth2_attack"), 100.0f, "a merge that changes the settings changes nothing");
            near (r.hostValue ("synth2_osc2_detune"), 0.0f, "nor adds a setting");
        }

        beginTest ("starting settings: not applied when the slot is already active (a restored project)");
        {
            Rig r;
            r.processor.setDeviceActive ("synth", 2, true);   // what a host restore leaves behind
            load (r, device ("{attack: 800}"));
            near (r.hostValue ("synth2_attack"), 5.0f, "left alone");
        }

        beginTest ("starting settings: synth 1 (switched on by a fresh instance) still gets them at its first placement");
        {
            Rig r;
            load (r, "root = Stack([bass])\nbass = Device(\"synth\", 1, [], null, \"Bass\", {attack: 1500, osc2_detune: 12, osc2_level: -6})\n");
            near (r.hostValue ("synth1_attack"), 1500.0f, "attack, ms");
            near (r.hostValue ("synth1_osc2_detune"), 12.0f, "detune, cents");
            near (r.hostValue ("synth1_osc2_level"), -6.0f, "level, dB");
            r.setHost ("synth1_attack", 200.0f);
            patch (r, "root = Stack([])\n");
            patch (r, "root = Stack([bass])\nbass = Device(\"synth\", 1, [], null, \"Bass\", {attack: 1500})\n");
            near (r.hostValue ("synth1_attack"), 200.0f, "a remount leaves synth 1 alone");
        }

        beginTest ("starting settings: the record of placed slots is saved, so a reopened project never re-applies them");
        {
            const auto synth1 = "root = Stack([bass])\nbass = Device(\"synth\", 1, [], null, \"Bass\", {attack: 1500})\n";
            juce::MemoryBlock state;
            {
                Rig r;
                load (r, synth1);
                r.setHost ("synth1_attack", 200.0f);
                r.processor.getStateInformation (state);
            }
            Rig reopened;
            reopened.processor.setStateInformation (state.getData(), (int) state.getSize());
            load (reopened, synth1);
            near (reopened.hostValue ("synth1_attack"), 200.0f, "the person's value stands after a reopen");
        }

        beginTest ("starting settings: an older saved state with no placed record applies them at first placement");
        {
            Rig saved;
            juce::MemoryBlock state;
            saved.processor.getStateInformation (state);
            auto tree = juce::ValueTree::readFromData (state.getData(), state.getSize());
            tree.getChildWithName (dspcore::savedstate::panel).removeProperty ("placed", nullptr);
            juce::MemoryBlock old;
            { juce::MemoryOutputStream out (old, false); tree.writeToStream (out); }
            Rig r;
            r.processor.setStateInformation (old.getData(), (int) old.getSize());
            load (r, "root = Stack([bass])\nbass = Device(\"synth\", 1, [], null, \"Bass\", {attack: 1500})\n");
            near (r.hostValue ("synth1_attack"), 1500.0f, "applied");
        }

        beginTest ("starting settings: an unknown or wrongly typed key is dropped with a diagnostic, the rest still applies");
        {
            Rig r;
            load (r, device ("{bogus: 1, attack: \"slow\", osc2_detune: 12}"));
            near (r.hostValue ("synth2_osc2_detune"), 12.0f, "the good key applied");
            near (r.hostValue ("synth2_attack"), 5.0f, "a wrong-kind value is not applied");
            const auto text = problems (r.panel.diagnostics());
            expect (text.contains ("bogus") && text.contains ("attack"), "both are reported: " + text);
        }

        beginTest ("starting settings: values are clamped to the parameter's range");
        {
            Rig r;
            load (r, device ("{attack: 99999, osc2_detune: -500}"));
            near (r.hostValue ("synth2_attack"), 10000.0f, "attack tops out");
            near (r.hostValue ("synth2_osc2_detune"), -50.0f, "detune bottoms out");
        }

        beginTest ("starting settings: an effect's settings land after its type's defaults");
        {
            Rig r;
            load (r, "root = Stack([comp])\ncomp = Device(\"effect\", 2, [], \"Compressor\", null, {p1: 0.3})\n");
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expectEquals ((int) r.hostValue ("fx2_type"), 1, "a compressor");
            near (r.hostValue ("fx2_p1"), 0.3f, "p1 is the starting setting, not the compressor's default");
            near (r.hostValue ("fx2_p2"), dspcore::fxDefaultsFor (1)->p[1], "p2 is the compressor's default");
        }
    }

    void groove()
    {
        beginTest ("the preamble's groove example runs set_pattern for pads 1, 3 and 7");
        {
            // Request 1's panel (the grid and its sixteen pads), then the follow-up exactly as the preamble teaches it.
            juce::String pads = "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n";

            for (int n = 1; n <= 16; ++n)
                pads << "p" << n << " = Pad(" << n << ")\n";

            Rig r;
            r.panel.setSize (1100, 900);
            r.panel.push (pads + sixteenGrooveProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();

            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (sixteenGrooveProgram().startsWith ("root = Stack([grid, side], \"row\")"), "root is a row Stack with the grid first");

            // The layout of the mockup: the pads on the left, the Cards in a column on their right, the filters in the pads' order.
            auto* grid = r.panel.reconciler().find ("grid");
            auto* groovePanel = r.panel.reconciler().find ("grooveCard");
            auto* filterPanel = r.panel.reconciler().find ("filterCard");
            expect (grid != nullptr && groovePanel != nullptr && filterPanel != nullptr, "the grid and both Cards exist");

            if (grid != nullptr && groovePanel != nullptr && filterPanel != nullptr)
            {
                expect (groovePanel->getScreenX() >= grid->getScreenBounds().getRight(), "the Cards sit to the right of the pads");
                expect (filterPanel->getScreenX() == groovePanel->getScreenX(), "in one column");
                expect (filterPanel->getScreenY() > groovePanel->getScreenY(), "GROOVE above FILTERS");
                expect (groovePanel->getScreenY() <= grid->getScreenY() + 40, "the column starts level with the pads");

                const auto at = [&] (int pad) { return r.panel.reconciler().find ("f" + juce::String (pad)); };

                for (int pad = 1; pad <= 16; ++pad)
                    expect (at (pad) != nullptr, "cutoff knob " + juce::String (pad));

                // Two rows of eight in the pad grid's convention: pads 9 to 16 on top, 1 to 8 below, pad 1 at bottom left.
                if (at (1) != nullptr && at (8) != nullptr && at (9) != nullptr && at (16) != nullptr)
                {
                    expect (at (1)->getScreenX() == at (9)->getScreenX(), "pad 1 under pad 9");
                    expect (at (1)->getScreenY() > at (9)->getScreenY(), "pad 1 is on the bottom row");
                    expect (at (8)->getScreenX() == at (16)->getScreenX() && at (8)->getScreenX() > at (1)->getScreenX(), "pad 8 is bottom right");
                    expect (at (2)->getScreenX() > at (1)->getScreenX() && at (2)->getScreenY() == at (1)->getScreenY(), "pad 2 is right of pad 1");
                }
            }

            expect (r.processor.getEngine().sequencer().storedPattern (0)[0] == 0, "nothing runs on load");
            expect (r.patternCalls.empty(), "a Mutation runs only from a click");

            auto* button = formtest::fmFind<juce::Button> (r.panel.reconciler().find ("groove"));
            expect (button != nullptr, "the groove Button exists");

            if (button != nullptr)
            {
                button->triggerClick();
                formtest::fmWaitFor ([&] { return r.patternCalls.size() >= 3; }, 3000);
            }

            expectEquals ((int) r.patternCalls.size(), 3, "one set_pattern per pad");

            if (r.patternCalls.size() == 3)
            {
                expectEquals (r.patternCalls[0].first, 1);
                expectEquals (r.patternCalls[1].first, 3);
                expectEquals (r.patternCalls[2].first, 7);
                expectEquals (r.patternCalls[0].second[8], 112, "kick on step 9");
                expectEquals (r.patternCalls[1].second[4], 112, "snare on step 5");
                expectEquals (r.patternCalls[2].second[1], 60, "hat on every step");
            }

            // The play switch drives seq_play: a click moves the parameter.
            expect (! (bool) *r.processor.parameters().getRawParameterValue ("seq_play"), "stopped to begin with");

            if (auto* toggle = formtest::fmFind<juce::Button> (r.panel.reconciler().find ("play")))
            {
                toggle->triggerClick();
                formtest::fmWaitFor ([&] { return *r.processor.parameters().getRawParameterValue ("seq_play") > 0.5f; }, 3000);
                expect (*r.processor.parameters().getRawParameterValue ("seq_play") > 0.5f, "the play switch turned seq_play on");
            }
            else
            {
                expect (false, "the play switch exists");
            }
        }

        beginTest ("the preamble's 1988 example turns pads_lofi on and shows the seconds left");
        {
            Rig r;
            r.bridge.addReadOnly (sixteen::sampleSecondsNames());
            sixteen::publishSampleSeconds (r.bridge, 9.87);   // the editor publishes before any panel is drawn
            r.panel.push (sixteenLofiProgram() + "root = Stack([lofi, seconds])\n");
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            auto* bar = dynamic_cast<audio::Progress*> (r.panel.reconciler().find ("seconds"));
            expect (bar != nullptr, "the Progress is there");

            if (bar != nullptr)
            {
                expectWithinAbsoluteError (bar->fraction(), 16.1 / 26.0, 1.0e-9, "seconds left out of 26");
                expectEquals (bar->labelText(), juce::String ("Seconds left"));
            }

            expect (! (bool) *r.processor.parameters().getRawParameterValue ("pads_lofi"), "lo-fi off to begin with");

            if (auto* toggle = formtest::fmFind<juce::Button> (r.panel.reconciler().find ("lofi")))
            {
                toggle->triggerClick();
                formtest::fmWaitFor ([&] { return *r.processor.parameters().getRawParameterValue ("pads_lofi") > 0.5f; }, 3000);
                expect (*r.processor.parameters().getRawParameterValue ("pads_lofi") > 0.5f, "the 1988 switch turned pads_lofi on");
            }
            else
            {
                expect (false, "the 1988 switch exists");
            }
        }

        beginTest ("list_devices reports the rack");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            const auto rack = callTool (t, "list_devices", "{}");
            expect (rack.ok, rack.message);
            const auto* list = rack.data.getArray();
            expect (list != nullptr && list->size() == 12, "pads, three synths, eight effects");

            if (list != nullptr && list->size() == 12)
            {
                expectEquals ((*list)[0]["device"].toString(), juce::String ("pads"));
                expect ((bool) (*list)[0]["active"] && (int) (*list)[0]["position"] == 1 && ! (bool) (*list)[0]["bypass"], "pads are on at 1");
                expect ((*list)[0]["input"].isVoid(), "pads have no input");
                expect ((bool) (*list)[1]["active"] && (int) (*list)[1]["position"] == 2, "synth 1 is on at 2");
                expect (! (bool) (*list)[2]["active"] && (*list)[2]["kind"].toString() == "synth", "synth 2 is off");
                expectEquals ((*list)[4]["device"].toString(), juce::String ("fx1"));
                expectEquals ((*list)[4]["input"].toString(), juce::String ("Auto"));
                expectEquals ((int) (*list)[4]["position"], 5);
            }

            const auto modules = callTool (t, "list_modules", "{}");
            expect (modules.ok && modules.data.getArray() != nullptr && modules.data.getArray()->size() == 13, "twelve slots and the master");
            expect (! callTool (t, "list_devices", R"({"x": 1})").ok, "list_devices takes nothing");
        }

        beginTest ("a new device goes after the last active one");
        {
            SixteenProcessor p;
            expectEquals (p.devicePosition ("pads", 1), 1);
            expectEquals (p.devicePosition ("synth", 1), 2);
            p.setDeviceActive ("effect", 3, true);
            expect (p.getEngine().isActive (dspcore::fxId (2)), "fx3 on");
            expectEquals (p.devicePosition ("effect", 3), 3, "after synth 1, not at its default of 7");
            p.setDeviceActive ("synth", 2, true);
            expectEquals (p.devicePosition ("synth", 2), 4, "after the effect");
            p.setDeviceActive ("synth", 2, true);
            expectEquals (p.devicePosition ("synth", 2), 4, "already on: it does not move");
            p.setDeviceActive ("synth", 2, false);
            expect (! p.getEngine().isActive (dspcore::synthId (1)), "synth 2 off");
            expectEquals (p.devicePosition ("synth", 2), 4, "off keeps its place");
            p.setDeviceActive ("pads", 2, true);   // a bad slot does nothing
            expect (p.setDeviceEffectType (3, "delay") && ! p.setDeviceEffectType (3, "Nonsense") && ! p.setDeviceEffectType (9, "EQ"), "types by name");
            expectEquals ((int) *p.parameters().getRawParameterValue ("fx3_type"), 2, "Delay is kind 2");
        }

        beginTest ("devices keep rack order when one is switched off and on again");
        {
            SixteenProcessor p;
            p.setDeviceActive ("synth", 2, true);
            p.setDeviceActive ("synth", 3, true);
            p.setDeviceActive ("effect", 1, true);
            expect (p.devicePosition ("synth", 2) == 3 && p.devicePosition ("synth", 3) == 4 && p.devicePosition ("effect", 1) == 5, "A, B, C at 3, 4, 5");
            p.setDeviceActive ("synth", 2, false);   // unmount and remount the first
            p.setDeviceActive ("synth", 2, true);
            expect (p.devicePosition ("synth", 2) == 3 && p.devicePosition ("synth", 3) == 4 && p.devicePosition ("effect", 1) == 5, "still A, B, C");

            p.setDeviceActive ("synth", 2, false);
            p.parameters().getParameter ("synth2_position")->setValueNotifyingHost (p.parameters().getParameter ("synth2_position")->convertTo0to1 (4.0f));
            p.setDeviceActive ("synth", 2, true);   // its old place is taken by synth 3: it goes after the last
            expectEquals (p.devicePosition ("synth", 2), 6, "a colliding position is replaced");
            expectEquals (p.devicePosition ("synth", 3), 4);
        }

        beginTest ("add_device switches the lowest free slot on and answers it");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            const auto first = callTool (t, "add_device", R"({"kind": "synth"})");
            expect (first.ok, first.message);
            expectEquals (first.data["device"].toString(), juce::String ("synth2"));
            expectEquals ((int) first.data["position"], 3);
            const auto delay = callTool (t, "add_device", R"({"kind": "effect", "effect_type": "Delay", "position": 2})");
            expect (delay.ok, delay.message);
            expectEquals (delay.data["device"].toString(), juce::String ("fx1"));
            expectEquals ((int) delay.data["position"], 2);
            expectEquals ((int) *p.parameters().getRawParameterValue ("fx1_type"), 2, "a delay");
            expect (! callTool (t, "add_device", R"({"kind": "effect", "effect_type": "Nonsense"})").ok, "an unknown type is refused");
            expect (! callTool (t, "add_device", R"({"kind": "synth", "effect_type": "Delay"})").ok, "effect_type is for effects");
            expect (! callTool (t, "add_device", R"({"kind": "drum"})").ok && ! callTool (t, "add_device", R"({"kind": "synth", "position": 13})").ok, "bad kind and position");
        }

        beginTest ("add_device with no free slot names replaceable devices");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            expect (callTool (t, "add_device", R"({"kind": "synth"})").ok && callTool (t, "add_device", R"({"kind": "synth"})").ok);
            const auto full = callTool (t, "add_device", R"({"kind": "synth"})");
            expect (! full.ok && full.code == "tool-error", "all three synths are on");
            const auto* names = full.data["replaceable"].getArray();
            expect (names != nullptr && names->size() == 3, "the three synths could be replaced");

            if (names != nullptr && names->size() == 3)
                expectEquals ((*names)[0].toString() + "," + (*names)[2].toString(), juce::String ("synth1,synth3"));

            expect (full.message.contains ("synth1") && ! full.message.contains ("/"), full.message);
            expectEquals (full.message, juce::String ("Every synth slot is in use; remove one of these first: synth1, synth2, synth3."));
            // The runtime hands a failed tool's message to the model and keeps `data` for the host (ToolResult has no other
            // top-level field), so the exact payload is { replaceable } in data and the same names in the message.
            expectEquals (juce::JSON::toString (full.data), juce::JSON::toString (juce::JSON::parse (R"({"replaceable":["synth1","synth2","synth3"]})")));
            const auto pads = callTool (t, "add_device", R"({"kind": "pads"})");
            expect (! pads.ok && pads.data["replaceable"].getArray() != nullptr && pads.data["replaceable"].getArray()->size() == 1, "the pads are on and cannot be added twice");
        }

        beginTest ("set_effect writes the type's defaults");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            const auto raw = [&p] (const juce::String& id) { return (double) *p.parameters().getRawParameterValue (id); };
            p.parameters().getParameter ("fx2_p1")->setValueNotifyingHost (0.9f);   // a person's value, before the type changes
            expect (! p.getEngine().isActive (dspcore::fxId (1)), "fx2 starts off");

            const auto comp = callTool (t, "set_effect", R"({"slot": 2, "type": "Compressor"})");
            expect (comp.ok, comp.message);
            expectEquals (juce::JSON::toString (comp.data), juce::JSON::toString (juce::JSON::parse (R"({"slot":2,"type":"Compressor"})")), "answers { slot, type }");
            expectEquals ((int) raw ("fx2_type"), 1, "Compressor is kind 1");
            expect (p.getEngine().isActive (dspcore::fxId (1)), "set_effect switches the slot on");

            const auto compressor = dspcore::fxDefaultsFor (1);

            for (int i = 0; i < 6; ++i)
                expectWithinAbsoluteError (raw ("fx2_p" + juce::String (i + 1)), (double) compressor->p[(size_t) i], 1.0e-6, "compressor p" + juce::String (i + 1));

            expectWithinAbsoluteError (raw ("fx2_mix"), (double) compressor->mix, 1.0e-3, "compressor mix");

            const auto eq = callTool (t, "set_effect", R"({"slot": 2, "type": "EQ"})");
            expect (eq.ok, eq.message);
            expectEquals ((int) raw ("fx2_type"), 0, "EQ is kind 0");
            const auto eqDefaults = dspcore::fxDefaultsFor (0);

            for (int i = 0; i < 6; ++i)
                expectWithinAbsoluteError (raw ("fx2_p" + juce::String (i + 1)), (double) eqDefaults->p[(size_t) i], 1.0e-6, "EQ p" + juce::String (i + 1));

            expectEquals ((int) raw ("fx1_type"), 0, "other slots untouched");
            expect (! p.getEngine().isActive (dspcore::fxId (0)), "fx1 still off");
        }

        beginTest ("set_effect to the type a slot already has keeps the person's settings; a new type brings its defaults");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            const auto raw = [&p] (const juce::String& id) { return (double) *p.parameters().getRawParameterValue (id); };
            expect (callTool (t, "set_effect", R"({"slot": 2, "type": "Compressor"})").ok);
            p.parameters().getParameter ("fx2_p1")->setValueNotifyingHost (0.3f);
            p.parameters().getParameter ("fx2_mix")->setValueNotifyingHost (p.parameters().getParameter ("fx2_mix")->convertTo0to1 (40.0f));

            const auto again = callTool (t, "set_effect", R"({"slot": 2, "type": "compressor"})");
            expect (again.ok, again.message);
            expectEquals (again.data["type"].toString(), juce::String ("Compressor"), "answers the canonical name");
            expectWithinAbsoluteError (raw ("fx2_p1"), 0.3, 1.0e-6, "a second press keeps the person's threshold");
            expectWithinAbsoluteError (raw ("fx2_mix"), 40.0, 1.0e-3, "and mix");

            const auto delay = callTool (t, "set_effect", R"({"slot": 2, "type": "Delay"})");
            expect (delay.ok, delay.message);
            const auto d = dspcore::fxDefaultsFor (2);
            expectWithinAbsoluteError (raw ("fx2_p1"), (double) d->p[0], 1.0e-6, "a real change writes the delay's p1");
            expectWithinAbsoluteError (raw ("fx2_mix"), (double) d->mix, 1.0e-3, "and its mix");
        }

        beginTest ("set_effect refuses bad input with a plain tool-error");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            expect (p.setDeviceEffectType (2, "Delay"));
            p.parameters().getParameter ("fx2_p1")->setValueNotifyingHost (0.9f);

            const auto check = [&] (const char* args, const juce::String& says)
            {
                const auto r = callTool (t, "set_effect", args);
                expect (! r.ok && r.code == "tool-error", juce::String ("tool-error for ") + args);
                expect (r.message.contains (says), juce::String (args) + " says \"" + says + "\": " + r.message);
                expect (! r.message.contains ("/") && ! r.message.contains ("\\"), "no path in " + r.message);
            };

            check (R"({"slot": 0, "type": "EQ"})", "1 to 8");
            check (R"({"slot": 9, "type": "EQ"})", "1 to 8");
            check (R"({"slot": 2.5, "type": "EQ"})", "1 to 8");
            check (R"({"slot": "2", "type": "EQ"})", "1 to 8");
            check (R"({"type": "EQ"})", "1 to 8");
            check (R"({"slot": 2})", "EQ, Compressor");
            check (R"({"slot": 2, "type": 3})", "EQ, Compressor");
            check (R"({"slot": 2, "type": ""})", "needs type");
            check (R"({"slot": 2, "type": "   "})", "needs type");
            check (R"({"slot": 2, "type": "Nonsense"})", "EQ, Compressor");
            check (R"({"slot": 2, "type": "EQ", "mix": 50})", "no argument named mix");

            expectEquals ((int) *p.parameters().getRawParameterValue ("fx2_type"), 2, "still a delay");
            expectWithinAbsoluteError ((double) *p.parameters().getRawParameterValue ("fx2_p1"), 0.9, 1.0e-6, "its p1 untouched");
            expect (! p.getEngine().isActive (dspcore::fxId (1)), "and still off");

            sixteen::SixteenTools noRack ([] (int, int) { return true; }, kitManifest());
            const auto none = callTool (noRack, "set_effect", R"({"slot": 1, "type": "EQ"})");
            expect (! none.ok && none.code == "tool-error" && none.message == "This host has no rack.", none.message);
        }

        beginTest ("list_parameters answers the active devices' ranges and units");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            expect (! callTool (t, "list_parameters", R"({"device": "synth2"})").ok, "synth 2 is not on yet");
            expect (! callTool (t, "list_parameters", R"({"device": "nope"})").ok, "an unknown device");
            callTool (t, "add_device", R"({"kind": "synth"})");
            const auto answer = callTool (t, "list_parameters", R"({"device": "synth2"})");
            expect (answer.ok, answer.message);
            const juce::var* cutoff = nullptr;
            const juce::var* level = nullptr;

            if (const auto* list = answer.data.getArray())
                for (const auto& row : *list)
                {
                    if (row["id"].toString() == "synth2_cutoff")
                        cutoff = &row;

                    if (row["id"].toString() == "synth2_level")
                        level = &row;
                }

            // One default everywhere: the tool's 0 dB is the bridge's (the parameter's own, snapped, conversion), exactly.
            juce::RangedAudioParameter* levelParam = nullptr;

            for (auto* param : p.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param); ranged != nullptr && ranged->getParameterID() == "synth2_level")
                    levelParam = ranged;

            expect (level != nullptr && levelParam != nullptr, "synth2_level is listed");

            if (level != nullptr && levelParam != nullptr)
            {
                expectEquals ((double) (*level)["default"], (double) levelParam->convertFrom0to1 (levelParam->getDefaultValue()),
                              "list_parameters' default is the bound control's");
                expectEquals ((double) (*level)["default"], 0.0, "0 dB exactly");
            }

            expect (cutoff != nullptr, "synth2_cutoff is listed");

            if (cutoff != nullptr)
            {
                expectEquals ((*cutoff)["unit"].toString(), juce::String ("Hz"));
                expectEquals ((double) (*cutoff)["min"], 20.0);
                expectEquals ((double) (*cutoff)["max"], 20000.0);
            }

            const auto every = callTool (t, "list_parameters", "{}");
            expect (every.ok && every.data.getArray() != nullptr, every.message);
            bool hasSwing = false, hasFx = false;

            if (const auto* list = every.data.getArray())
                for (const auto& row : *list)
                {
                    hasSwing = hasSwing || row["id"].toString() == "seq_swing";
                    hasFx = hasFx || row["id"].toString().startsWith ("fx");
                }

            expect (hasSwing && ! hasFx, "the sequencer is there and no effect is on");
        }

        beginTest ("the preamble's synth example switches synth 2 on through a Device");
        {
            Rig r;
            expect (! r.processor.getEngine().isActive (dspcore::synthId (1)), "synth 2 starts off");
            r.panel.push ("root = Stack([bass])\n" + sixteenSynthProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (r.processor.getEngine().isActive (dspcore::synthId (1)), "the Device switched synth 2 on");
            expectEquals (r.processor.devicePosition ("synth", 2), 3, "after the pads and synth 1");
            expect (sixteenSystemPrompt (r.registry, kitManifest()).contains (sixteenSynthProgram()), "the prompt teaches exactly this text");
            r.panel.applyPatch ("root = Stack([])\n");
            r.panel.flushForTesting();
            formtest::fmPump();
            expect (! r.processor.getEngine().isActive (dspcore::synthId (1)), "removing the statement switched it off");
        }

        beginTest ("no two example programs in the prompt define the same statement name");
        {
            // Edit mode merges by statement name: a name two examples share lets a copied later example replace an earlier one's
            // statement. root is the one name every request writes on purpose.
            const auto namesOf = [] (const juce::String& program)
            {
                juce::StringArray names;

                for (const auto& line : juce::StringArray::fromLines (program))
                {
                    const auto name = line.upToFirstOccurrenceOf ("=", false, false).trim();

                    if (line.contains ("=") && name.isNotEmpty() && name.removeCharacters ("$_").containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
                        && name != "root")
                        names.add (name);
                }

                return names;
            };

            expect (sixteenSystemPrompt (Rig().registry, kitManifest()).contains ("grid = PadGrid([p1, p2,"), "the pads example writes grid and p1 to p16");
            juce::StringArray pads { "grid" };

            for (int pad = 1; pad <= 16; ++pad)
                pads.add ("p" + juce::String (pad));

            const std::vector<std::pair<juce::String, juce::StringArray>> examples {
                { "pads", pads }, { "groove", namesOf (sixteenGrooveProgram()) }, { "1988", namesOf (sixteenLofiProgram()) },
                { "samples", namesOf (sixteenSamplesProgram()) }, { "synth", namesOf (sixteenSynthProgram()) }, { "effects", namesOf (sixteenEffectsProgram()) },
                { "broadcast", namesOf (sixteenBroadcastProgram()) } };
            std::map<juce::String, juce::String> owner;
            juce::StringArray clashes;

            for (const auto& [example, names] : examples)
            {
                expect (! names.isEmpty(), example + " defines statements");

                for (const auto& name : names)
                {
                    if (const auto found = owner.find (name); found != owner.end() && found->second != example)
                        clashes.add (name + " (" + found->second + " and " + example + ")");

                    owner.emplace (name, example);
                }
            }

            expect (clashes.isEmpty(), "shared names: " + clashes.joinIntoString (", "));
        }

        beginTest ("request 6: EQ and Compressor Devices and an output Meter parse, mount and bind");
        {
            Rig r;
            r.bridge.addReadOnly (sixteen::analysisNames());
            dspcore::AnalysisReadout silence;   // the editor's timer publishes the analysis long before a reply lands
            silence.peakDb = silence.rmsDb = { -200.0, -200.0 };
            silence.spectrum.fill (-200.0f);
            sixteen::publishAnalysis (r.bridge, silence);
            r.panel.push ("root = Stack([eq, comp, masterOut])\n" + sixteenEffectsProgram());
            r.panel.end();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();
            expect (r.panel.diagnostics().empty(), "no diagnostics: " + problems (r.panel.diagnostics()));
            expect (sixteenSystemPrompt (r.registry, kitManifest()).contains (sixteenEffectsProgram()), "the prompt teaches exactly this text");

            const auto& engine = r.processor.getEngine();
            expect (engine.isActive (dspcore::fxId (0)) && engine.isActive (dspcore::fxId (1)), "fx1 and fx2 switched on by their Devices");
            expectEquals ((int) r.hostValue ("fx1_type"), 0, "fx1 is the EQ");
            expectEquals ((int) r.hostValue ("fx2_type"), 1, "fx2 is the Compressor");
            expect (r.processor.devicePosition ("effect", 1) > r.processor.devicePosition ("pads", 1), "the effects come after the pads");

            // Every knob of both devices is bound: the host moves it, the store and the knob's dial follow.
            const auto dialOf = [&r] (const juce::String& statement) -> juce::Slider*
            {
                auto* c = r.panel.reconciler().find (statement);

                if (c == nullptr)
                    return nullptr;

                if (auto* s = dynamic_cast<juce::Slider*> (c))
                    return s;

                for (auto* child : c->getChildren())
                    if (auto* s = dynamic_cast<juce::Slider*> (child))
                        return s;

                return nullptr;
            };

            for (const auto& [statement, id] : std::vector<std::pair<juce::String, juce::String>> {
                     { "eqLowGain", "fx1_p1" }, { "eqLowFreq", "fx1_p2" }, { "eqMidGain", "fx1_p3" }, { "eqMidFreq", "fx1_p4" },
                     { "eqHighGain", "fx1_p5" }, { "eqHighFreq", "fx1_p6" }, { "eqMix", "fx1_mix" },
                     { "compThreshold", "fx2_p1" }, { "compRatio", "fx2_p2" }, { "compAttack", "fx2_p3" }, { "compRelease", "fx2_p4" },
                     { "compMakeup", "fx2_p5" }, { "compMix", "fx2_mix" } })
            {
                const auto target = id.endsWith ("_mix") ? 40.0f : 0.25f;
                const auto held = r.setHost (id, target);
                expectWithinAbsoluteError ((double) r.panel.runtime().store().get ("$" + id), (double) held, 1.0e-3, statement + " store follows " + id);
                r.panel.flushForTesting();
                formtest::fmPump();
                auto* dial = dialOf (statement);
                expect (dial != nullptr, statement + " is a Knob with a dial");

                if (dial != nullptr)
                    expectWithinAbsoluteError (dial->getValue(), (double) held, 1.0e-3, statement + " dial shows " + id);
            }

            // And the other way: a person turning one knob per device moves the host parameter.
            for (const auto& [statement, id, value] : std::vector<std::tuple<juce::String, juce::String, double>> { { "eqMidGain", "fx1_p3", 0.7 }, { "compMix", "fx2_mix", 65.0 } })
            {
                auto* dial = dialOf (statement);
                expect (dial != nullptr, statement + " has a dial");

                if (dial != nullptr)
                {
                    dial->setValue (value, juce::sendNotificationSync);
                    formtest::fmWaitFor ([&, param = id, want = value] { return std::abs ((double) r.hostValue (param) - want) < 1.0e-3; }, 3000);
                    expectWithinAbsoluteError ((double) r.hostValue (id), value, 1.0e-3, statement + " dial moves " + id);
                }
            }

            // The bypass is the Device header's switch (one per device; the example has no second one in its Out card).
            expect (r.panel.reconciler().find ("eqBypass") == nullptr && r.panel.reconciler().find ("compBypass") == nullptr, "no duplicate bypass switch");

            for (const auto& [statement, id] : std::vector<std::pair<juce::String, juce::String>> { { "eq", "fx1_bypass" }, { "comp", "fx2_bypass" } })
            {
                auto* bypass = buttonIn (r.panel.reconciler().find (statement), "Bypass");
                expect (bypass != nullptr, statement + "'s header has a bypass switch");

                if (bypass != nullptr)
                {
                    bypass->triggerClick();
                    formtest::fmWaitFor ([&] { return r.hostValue (id) > 0.5f; }, 3000);
                    expect (r.hostValue (id) > 0.5f, statement + " turns " + id + " on");
                }
            }

            dspcore::AnalysisReadout readout;
            readout.peakDb = { -12.0, -24.0 };
            readout.rmsDb = { -18.0, -30.0 };
            readout.spectrum.fill (-40.0f);
            sixteen::publishAnalysis (r.bridge, readout);
            r.panel.flushForTesting();
            formtest::fmPump();

            auto* meter = dynamic_cast<audio::Meter*> (r.panel.reconciler().find ("meter"));
            auto* spectrum = dynamic_cast<audio::Spectrum*> (r.panel.reconciler().find ("spectrum"));
            expect (meter != nullptr && spectrum != nullptr, "a Meter and a Spectrum");

            if (meter != nullptr)
                expect (juce::exactlyEqual (meter->levelDb (0), -12.0) && juce::exactlyEqual (meter->levelDb (1), -24.0), "the meter shows the master peak: " + juce::String (meter->levelDb (0)) + ", " + juce::String (meter->levelDb (1)));

            if (spectrum != nullptr)
                expect (spectrum->bands().size() == 64 && juce::exactlyEqual (spectrum->bands()[10], -40.0), "the spectrum shows $spectrum");
        }

        beginTest ("set_pattern reaches the engine: pad n is index n - 1, steps fill 1 to 16, the rest are off");
        {
            SixteenProcessor p;
            std::array<int, 16> steps {};

            for (int i = 0; i < 16; ++i)
                steps[(size_t) i] = i + 1;

            expect (p.setToolPattern (1, steps), "pad 1");
            expect (p.setToolPattern (16, steps), "pad 16");
            expect (! p.setToolPattern (0, steps) && ! p.setToolPattern (17, steps), "pads outside 1 to 16 are refused");

            const auto& seq = p.getEngine().sequencer();

            for (const int index : { 0, 15 })
            {
                const auto& stored = seq.storedPattern (index);

                for (int i = 0; i < 16; ++i)
                    expectEquals ((int) stored[(size_t) i], i + 1, "pad index " + juce::String (index) + " step " + juce::String (i + 1));

                for (size_t i = 16; i < stored.size(); ++i)
                    expectEquals ((int) stored[i], 0, "step " + juce::String ((int) i + 1) + " is off");
            }

            expectEquals ((int) seq.storedPattern (1)[0], 0, "pad 2 is untouched");
            expectEquals ((int) seq.storedPattern (14)[0], 0, "pad 15 is untouched");
        }
    }


    /** Task 12 (S9): move, bypass and remove, from the header keys and the tools; the removed set survives a reopen. */
    void rackEdits()
    {
        const auto position = [] (SixteenProcessor& p, const char* device)
        {
            const juce::String d (device);
            const auto kind = d == "pads" ? juce::String ("pads") : d.startsWith ("synth") ? juce::String ("synth") : juce::String ("effect");
            const auto slot = d == "pads" ? 1 : d.getTrailingIntValue();
            return p.devicePosition (kind, slot);
        };

        beginTest ("move shifts the devices between");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            p.setDeviceActive ("synth", 2, true);
            p.setDeviceActive ("effect", 1, true);
            p.setDeviceActive ("effect", 2, true);   // pads 1, synth1 2, synth2 3, fx1 4, fx2 5

            GestureLog log (p);
            const auto moved = callTool (t, "move_device", R"({"device": "fx2", "position": 2})");
            expect (moved.ok, moved.message);
            expectEquals ((int) moved.data["position"], 2, "it answers the new place");
            expectEquals (position (p, "pads"), 1, "above the new place: unchanged");
            expectEquals (position (p, "fx2"), 2);
            expect (position (p, "synth1") == 3 && position (p, "synth2") == 4 && position (p, "fx1") == 5, "the devices between move down one");
            log.began.sort (false);
            expectEquals (log.began.joinIntoString (","), juce::String ("fx1_position,fx2_position,synth1_position,synth2_position"),
                          "each changed position is written with a gesture, the rest are not touched");

            expect (callTool (t, "move_device", R"({"device": "synth1", "position": 5})").ok);
            expect (position (p, "synth2") == 3 && position (p, "fx1") == 4 && position (p, "synth1") == 5, "moving down: the devices between move up one");
            expect (position (p, "pads") == 1 && position (p, "fx2") == 2, "the rest stay");

            expect (callTool (t, "move_device", R"({"device": "pads", "position": 12})").ok);
            expectEquals (position (p, "pads"), 5, "past the end is the end");

            for (const auto* bad : { R"({"device": "fx9", "position": 2})", R"({"device": "synth3", "position": 2})",
                                     R"({"device": "fx1", "position": 0})", R"({"device": "fx1"})", R"({"device": "fx1", "position": 2, "x": 1})" })
            {
                const auto r = callTool (t, "move_device", bad);
                expect (! r.ok && r.code == "tool-error" && ! r.message.contains ("/"), juce::String (bad) + " -> " + r.message);
            }
        }

        beginTest ("move with input sets fx input");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            p.setDeviceActive ("effect", 1, true);   // pads 1, synth1 2, fx1 3
            const auto inputOf = [&p] { return dynamic_cast<juce::AudioParameterChoice*> (p.parameters().getParameter ("fx1_input"))->getCurrentChoiceName(); };

            const auto moved = callTool (t, "move_device", R"({"device": "fx1", "position": 1, "input": "Synth 1 pre-filter"})");
            expect (moved.ok, moved.message);
            expectEquals (inputOf(), juce::String ("Synth 1 pre-filter"), "the delay now hears the synth before its filter");
            expectEquals (moved.data["input"].toString(), juce::String ("Synth 1 pre-filter"));
            expectEquals (position (p, "fx1"), 1);

            expect (callTool (t, "move_device", R"({"device": "fx1", "position": 1, "input": "Pads"})").ok, "the same place, a new input");
            expectEquals (inputOf(), juce::String ("Pads"));

            const auto unknown = callTool (t, "move_device", R"({"device": "fx1", "position": 1, "input": "Synth 9"})");
            expect (! unknown.ok && unknown.message.contains ("Synth 1 pre-filter"), "an unknown input names the choices: " + unknown.message);
            expectEquals (inputOf(), juce::String ("Pads"), "and changes nothing");
            expect (! callTool (t, "move_device", R"({"device": "synth1", "position": 2, "input": "Pads"})").ok, "input is for an effect");
        }

        beginTest ("remove while playing");
        {
            constexpr int block = 64, removeBlock = 150, total = 16000;
            const auto fade = (size_t) std::lround (0.020 * 48000.0);
            const auto render = [] (SixteenProcessor& p, int samples, const std::function<void (int)>& before, bool note = true)
            {
                std::vector<float> out;
                juce::AudioBuffer<float> buffer (2, block);

                for (int b = 0; b * block < samples; ++b)
                {
                    if (before)
                        before (b);

                    juce::MidiBuffer midi;

                    if (b == 0 && note)
                        midi.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);   // synth 1, held

                    buffer.clear();
                    p.processBlock (buffer, midi);
                    out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);
                    p.getEngine().rebuildConnections();   // as the processor's timer would, between blocks
                }

                return out;
            };
            const auto maxStep = [] (const std::vector<float>& x, size_t from, size_t to)
            {
                float d = 0.0f;

                for (auto i = from + 1; i < juce::jmin (to, x.size()); ++i)
                    d = std::max (d, std::abs (x[i] - x[i - 1]));

                return d;
            };

            SixteenProcessor kept, removed;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, removed.toolRackHost());

            for (auto* p : { &kept, &removed })
                p->prepareToPlay (48000.0, block);

            const auto ref = render (kept, total, {});
            lang::ToolResult answer;
            const auto y = render (removed, total, [&] (int b) { if (b == removeBlock) answer = callTool (t, "remove_device", R"({"device": "synth1"})"); });
            const auto at = (size_t) (removeBlock * block + removed.getLatencySamples());

            expect (answer.ok, answer.message);
            expect (removed.isDeviceRemoved ("synth", 1) && ! removed.getEngine().isActive (dspcore::synthId (0)), "marked removed and switched off");
            float before = 0.0f;

            for (size_t i = 0; i < at; ++i)
                before = std::max (before, std::abs (y[i] - ref[i]));

            expectEquals (before, 0.0f, "unchanged before the remove");
            expectGreaterThan (std::abs (y[at + fade / 2]), 0.0f, "still sounding halfway: a 20 ms fade, not a cut");
            float after = 0.0f;

            for (auto i = at + fade; i < y.size(); ++i)
                after = std::max (after, std::abs (y[i]));

            expectEquals (after, 0.0f, "silent from 20 ms on");
            expectLessOrEqual (maxStep (y, at, at + fade + 1), maxStep (ref, at - 4800, at + fade) * 1.01f, "no step larger than the steady signal's own: no click");

            removed.setDeviceActive ("synth", 1, false);   // its statement left the program
            removed.setDeviceActive ("synth", 1, true);    // and a Device for it came back
            expect (removed.getEngine().isActive (dspcore::synthId (0)) && ! removed.isDeviceRemoved ("synth", 1), "back on, no longer marked");
            const auto again = render (removed, 9600, {}, false);   // no new note-on
            float stuck = 0.0f;

            for (const auto v : again)
                stuck = std::max (stuck, std::abs (v));

            expectEquals (stuck, 0.0f, "no stuck note: the held voice went with the removed node's reset");
        }

        beginTest ("removed device stays removed after restore");
        {
            const juce::String program ("root = Stack([bass])\nbass = Device(\"synth\", 2, [], null, \"Bass\")\n");
            const auto deviceIn = [] (Rig& r) { return dynamic_cast<audio::Device*> (r.panel.reconciler().find ("bass")); };
            juce::MemoryBlock state;
            {
                Rig r;
                load (r, program);
                expect (r.processor.getEngine().isActive (dspcore::synthId (1)), "the Device switched synth 2 on");
                const auto before = r.processor.devicePosition ("synth", 1);
                auto* remove = buttonIn (deviceIn (r), "Remove");
                expect (remove != nullptr, "the header has a remove key");

                if (remove != nullptr)
                    remove->triggerClick();

                formtest::fmPump();
                r.panel.flushForTesting();
                expect (! r.processor.getEngine().isActive (dspcore::synthId (1)), "the remove key took it off the rack");
                expect (deviceIn (r) != nullptr && deviceIn (r)->isCollapsed(), "and its panel collapsed");
                expect (r.program().contains ("bass = Device"), "while its statement is still in the program");
                expectEquals (r.processor.devicePosition ("synth", 1), before, "a device above it keeps its place");
                r.processor.setPanelSource (r.program());
                r.processor.getStateInformation (state);
            }

            Rig reopened;
            reopened.processor.setStateInformation (state.getData(), (int) state.getSize());
            load (reopened, program);   // the saved panel comes back over the restored engine
            expect (reopened.processor.isDeviceRemoved ("synth", 2), "the removed set was saved");
            expect (! reopened.processor.getEngine().isActive (dspcore::synthId (1)), "synth 2 stays off after the reopen");
            expect (deviceIn (reopened) != nullptr && deviceIn (reopened)->isCollapsed(), "its panel stays collapsed");

            patch (reopened, "root = Stack([])\n");   // the statement leaves: the mark goes with it
            expect (! reopened.processor.isDeviceRemoved ("synth", 2), "forgotten once the statement leaves");
            patch (reopened, program);
            expect (reopened.processor.getEngine().isActive (dspcore::synthId (1)), "a Device written again brings it back");
        }

        beginTest ("bypass switch bypasses with the spec 4 crossfade");
        {
            Rig r;
            load (r, "root = Stack([fx])\nfx = Device(\"effect\", 1, [], \"EQ\")\n");
            auto* bypass = buttonIn (r.panel.reconciler().find ("fx"), "Bypass");
            expect (bypass != nullptr && bypass->isVisible(), "the header has a bypass switch");

            if (bypass != nullptr)
            {
                GestureLog log (r.processor);
                bypass->triggerClick();
                formtest::fmWaitFor ([&] { return r.hostValue ("fx1_bypass") > 0.5f; }, 2000);
                expect (r.hostValue ("fx1_bypass") > 0.5f, "the switch bypasses fx1");
                expect (log.began.contains ("fx1_bypass"), "with a gesture, so a host records it");
                r.setHost ("fx1_bypass", 0.0f);
                formtest::fmWaitFor ([bypass] { return ! bypass->getToggleState(); }, 2000);
                expect (! bypass->getToggleState(), "and follows the host");
            }

            // The audio: EQ at -18 dB on a held synth note, bypassed at one block. Spec 4: a 10 ms crossfade to the dry signal.
            constexpr int block = 64, switchBlock = 150, total = 16000;
            const auto xfade = (size_t) std::lround (0.010 * 48000.0);
            const auto render = [] (bool bypassFromStart, int flipAt)
            {
                SixteenProcessor p;
                p.setDeviceActive ("effect", 1, true);   // after synth 1: it takes synth 1 (Auto)
                const auto set = [&p] (const char* id, float normalised) { p.parameters().getParameter (id)->setValueNotifyingHost (normalised); };
                set ("master_limiter", 0.0f);   // nothing level-dependent after the slot
                set ("fx1_p1", 0.0f);   set ("fx1_p2", 1.0f);   set ("fx1_p3", 0.0f);   set ("fx1_p5", 0.0f);   set ("fx1_p6", 0.0f);
                set ("fx1_bypass", bypassFromStart ? 1.0f : 0.0f);
                p.prepareToPlay (48000.0, block);
                std::vector<float> out;
                juce::AudioBuffer<float> buffer (2, block);

                for (int b = 0; b * block < total; ++b)
                {
                    if (b == flipAt)
                        set ("fx1_bypass", 1.0f);

                    juce::MidiBuffer midi;

                    if (b == 0)
                        midi.addEvent (juce::MidiMessage::noteOn (2, 57, (juce::uint8) 110), 0);

                    buffer.clear();
                    p.processBlock (buffer, midi);
                    out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);
                    p.getEngine().rebuildConnections();
                }

                return std::make_pair (out, p.getLatencySamples());
            };

            const auto [wet, latency] = render (false, -1);
            const auto dry = render (true, -1).first;
            const auto y = render (false, switchBlock).first;
            const auto at = (size_t) (switchBlock * block + latency);
            const auto diff = [] (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
            {
                float d = 0.0f;

                for (auto i = from; i < juce::jmin (to, a.size()); ++i)
                    d = std::max (d, std::abs (a[i] - b[i]));

                return d;
            };

            expectGreaterThan (diff (wet, dry, at, (size_t) total), 0.01f, "the EQ changes the sound");
            expectLessOrEqual (diff (y, wet, 0, at), 1.0e-6f, "the effect before the switch");
            expectLessOrEqual (diff (y, dry, at + xfade, (size_t) total), 1.0e-5f, "the dry signal 10 ms after it");
            const auto mid = at + xfade / 2;
            expectGreaterThan (diff (y, wet, mid, mid + 1), 1.0e-4f, "halfway: no longer the effect");
            expectGreaterThan (diff (y, dry, mid, mid + 1), 1.0e-4f, "and not yet the dry signal: a crossfade, not a cut");
        }
    }

    /** Decision 024: an effect's header says what it hears, from the engine's routing; prompt and readouts in its terms. */
    void signalPath()
    {
        const auto follows = [] (Rig& r, const char* statement, const juce::String& want)
        {
            auto* device = dynamic_cast<audio::Device*> (r.panel.reconciler().find (statement));
            r.processor.getEngine().rebuildConnections();
            formtest::fmWaitFor ([&] { return device != nullptr && device->followsText() == want; }, 2000);
            return device != nullptr ? device->followsText() : juce::String ("(no device)");
        };
        const juce::String bassAndDelay ("root = Stack([bass, dly])\nbass = Device(\"synth\", 2, [], null, \"Bass synth\")\ndly = Device(\"effect\", 1, [], \"Delay\")\n");

        beginTest ("effect header names its source");
        {
            Rig r;
            load (r, bassAndDelay);   // pads 1, synth 1 2, Bass synth 3, the delay 4: Auto takes the bass
            expectEquals (follows (r, "dly", "Follows Bass synth"), juce::String ("Follows Bass synth"), "the source Device's name");
            expectEquals (dynamic_cast<audio::Device*> (r.panel.reconciler().find ("bass"))->followsText(), juce::String(), "a synth has no such line");

            r.processor.parameters().getParameter ("fx1_input")->setValueNotifyingHost (
                r.processor.parameters().getParameter ("fx1_input")->convertTo0to1 (1.0f));   // Pads: no Device on the panel for them
            expectEquals (follows (r, "dly", "Follows Pads"), juce::String ("Follows Pads"), "else the engine's name");
        }

        beginTest ("effect header shows the silence diagnostic");
        {
            Rig r;
            load (r, "root = Stack([dly])\ndly = Device(\"effect\", 1, [], \"Delay\", null, {input: \"Synth 3\"})\n");
            const auto want = juce::String ("Fx 1 takes Synth 3, which is not in the rack; Fx 1 gets silence.");
            expectEquals (follows (r, "dly", want), want, "the engine's own words");
            expect (r.processor.getEngine().routingDiagnostics().contains (want), "the same line the engine reports");
        }

        beginTest ("header follows a move");
        {
            Rig r;
            load (r, bassAndDelay);
            expectEquals (follows (r, "dly", "Follows Bass synth"), juce::String ("Follows Bass synth"));
            auto* up = buttonIn (r.panel.reconciler().find ("dly"), "Up");
            expect (up != nullptr, "the header has a move-up key");

            if (up != nullptr)
                up->triggerClick();

            formtest::fmPump();
            expectEquals (r.processor.devicePosition ("effect", 1), 3, "the delay moved up one");
            expectEquals (r.processor.devicePosition ("synth", 2), 4, "the bass moved down one");
            expectEquals (follows (r, "dly", "Follows Synth 1"), juce::String ("Follows Synth 1"), "now the device above it is synth 1");
        }

        const auto effectsSection = []
        {
            Rig r;
            const auto prompt = sixteenSystemPrompt (r.registry, kitManifest());
            return prompt.fromFirstOccurrenceOf ("An effect's controls", true, false).upToFirstOccurrenceOf ("Three-band EQ, a compressor", false, false);
        }();

        beginTest ("prompt names the fx input choices");
        {
            SixteenProcessor p;
            const auto* input = dynamic_cast<juce::AudioParameterChoice*> (p.parameters().getParameter ("fx1_input"));
            expect (input != nullptr && input->choices.size() == 17);

            for (const auto& choice : input->choices)
                expect (effectsSection.contains ("\"" + choice + "\""), "the effects section names \"" + choice + "\"");

            expect (effectsSection.contains ("for the drums") && effectsSection.contains ("directly under"), "and teaches a source by its words and its place");
        }

        beginTest ("prompt lists only used settings per type");
        {
            for (const auto& kind : dspcore::fxKindTable)
            {
                const auto sentence = effectsSection.fromFirstOccurrenceOf (juce::String (kind.name) + ": p1 ", true, false).upToFirstOccurrenceOf (".", false, false);
                expect (sentence.isNotEmpty(), juce::String ("the prompt lists ") + kind.name);

                for (int i = 0; i < dspcore::numFxParams; ++i)
                {
                    const auto p = "p" + juce::String (i + 1);

                    if (i < dspcore::fxUsedSettings (kind.value))
                        expect (sentence.contains (p + " " + dspcore::fxSettingName (kind.value, i).toLowerCase()), sentence + " names " + p);
                    else
                        expect (! sentence.contains (p), sentence + " leaves out the unused " + p);
                }
            }

            // Every example binds only used settings: each $fx{n}_p{k} is within the used settings of fx{n}'s Device type.
            for (const auto& program : { sixteenEffectsProgram(), sixteenSynthProgram(), sixteenGrooveProgram() })
                for (int n = 1; n <= 8; ++n)
                {
                    const auto device = program.fromFirstOccurrenceOf ("Device(\"effect\", " + juce::String (n) + ",", false, false).upToFirstOccurrenceOf (")", false, false);
                    const auto type = device.fromLastOccurrenceOf (",", false, false).trim().unquoted();

                    for (int k = 1; k <= 6; ++k)
                        if (program.contains ("$fx" + juce::String (n) + "_p" + juce::String (k)))
                            for (const auto& kind : dspcore::fxKindTable)
                                if (type == kind.name)
                                    expect (k <= dspcore::fxUsedSettings (kind.value), "fx" + juce::String (n) + "_p" + juce::String (k) + " is a used " + type + " setting");
                }
        }
    }

    /** Controller ruling on S9: a Device's settings position, input and bypass apply when it first mounts and again whenever the
        model writes a different value; the same value on a re-parse or merge never re-applies, so a person's header click stands. */
    void spokenEdits()
    {
        const auto delayWith = [] (const juce::String& settings)
        {
            return "root = Stack([bass, dly])\nbass = Device(\"synth\", 2, [], null, \"Bass synth\")\n"
                   "dly = Device(\"effect\", 1, [], \"Delay\", null, " + settings + ")\n";
        };
        const auto heard = [] (Rig& r)
        {
            r.processor.getEngine().rebuildConnections();
            return r.processor.effectSource (1).name;
        };
        const auto deviceIn = [] (Rig& r, const char* statement) { return dynamic_cast<audio::Device*> (r.panel.reconciler().find (statement)); };
        // A new reply that writes `program`, as RequestController marks one (fix round 1): only a new reply re-applies a Device's edits.
        const auto reply = [] (Rig& r, const juce::String& program)
        {
            r.processor.beginReply();
            r.panel.beginPatch();   // streamed, as RequestController sends a reply: the panel renders it open, then ended
            r.panel.pushPatch (program);
            r.panel.flushForTesting();
            formtest::fmPump();
            r.processor.replyWroteDevices (program);
            r.panel.endPatch();
            r.panel.flushForTesting();
            formtest::fmPump();
            r.panel.flushForTesting();
            formtest::fmPump();
        };

        beginTest ("spoken move changes the device position");
        {
            Rig r;
            load (r, delayWith ("{position: 2}"));   // first mount: the program's place, not the end of the chain
            expectEquals (r.processor.devicePosition ("effect", 1), 2, "the delay mounts at 2");
            expect (r.processor.devicePosition ("synth", 1) == 3 && r.processor.devicePosition ("synth", 2) == 4, "the synths shift down one");
            expectEquals (heard (r), juce::String ("Pads"), "Auto: it now hears the pads, the device above it");

            reply (r, delayWith ("{position: 4}"));   // "move the delay after the bass"
            expectEquals (r.processor.devicePosition ("effect", 1), 4, "the edit moves it");
            expect (r.processor.devicePosition ("synth", 1) == 2 && r.processor.devicePosition ("synth", 2) == 3, "the devices between move up one");
            expectEquals (heard (r), juce::String ("Synth 2"), "and the sound follows: it hears the bass");
            expect (formtest::fmWaitFor ([&] { return deviceIn (r, "dly")->shownPosition() == 4; }, 2000), "the header shows 4");
        }

        beginTest ("spoken input change reroutes the effect");
        {
            Rig r;
            load (r, delayWith ("{}"));
            expectEquals (heard (r), juce::String ("Synth 2"), "after the bass, Auto hears the bass");

            reply (r, delayWith ("{input: \"Synth 2 pre-filter\"}"));   // "move the delay before the synth's filter"
            const auto* input = dynamic_cast<juce::AudioParameterChoice*> (r.processor.parameters().getParameter ("fx1_input"));
            expectEquals (input->getCurrentChoiceName(), juce::String ("Synth 2 pre-filter"));
            expectEquals (heard (r), juce::String ("Synth 2 pre-filter"), "the engine routes the synth's pre-filter tap into the delay");
            expect (formtest::fmWaitFor ([&] { return deviceIn (r, "dly")->followsText() == "Follows Bass synth before its filter"; }, 2000),
                    "the header says so: " + deviceIn (r, "dly")->followsText());
        }

        beginTest ("spoken bypass bypasses the device");
        {
            Rig r;
            load (r, delayWith ("{}"));
            GestureLog log (r.processor);
            auto* bypass = buttonIn (deviceIn (r, "dly"), "Bypass");

            reply (r, delayWith ("{bypass: true}"));   // "bypass the delay"
            expect (r.hostValue ("fx1_bypass") > 0.5f, "the edit bypasses fx1");
            expect (log.began.contains ("fx1_bypass"), "with a gesture, through the parameter the header switch writes (spec 4 crossfade)");
            expect (bypass != nullptr && formtest::fmWaitFor ([bypass] { return bypass->getToggleState(); }, 2000), "the header switch shows it");

            reply (r, delayWith ("{bypass: false}"));
            expect (r.hostValue ("fx1_bypass") < 0.5f, "and back in");

            reply (r, delayWith ("{bypass: \"yes\"}"));
            expect (r.hostValue ("fx1_bypass") < 0.5f, "a value of the wrong kind changes nothing");
            expect (problems (r.panel.diagnostics()).contains ("bypass"), "and is reported: " + problems (r.panel.diagnostics()));
        }

        beginTest ("same argument on re-parse keeps the person's click");
        {
            const auto program = delayWith ("{bypass: false, input: \"Auto\"}");
            juce::MemoryBlock state;
            {
                Rig r;
                load (r, program);
                expect (r.processor.devicePosition ("effect", 1) == 4 && r.hostValue ("fx1_bypass") < 0.5f, "mounted at 4, not bypassed");

                for (const auto* key : { "Bypass", "Up" })   // the person clicks the header
                    if (auto* b = buttonIn (deviceIn (r, "dly"), key))
                        b->triggerClick();

                formtest::fmPump();
                expect (r.hostValue ("fx1_bypass") > 0.5f && r.processor.devicePosition ("effect", 1) == 3, "the clicks took");

                patch (r, program);   // a re-parse of the same reply (no new reply)
                r.processor.beginReply();   // a new reply that edits something else and does not write the Device
                r.processor.replyWroteDevices ("note = TextContent(\"later\")\n");
                patch (r, program + "note = TextContent(\"later\")\n");
                expect (r.hostValue ("fx1_bypass") > 0.5f, "the person's bypass stands");
                expectEquals (r.processor.devicePosition ("effect", 1), 3, "the person's move stands");

                r.processor.setPanelSource (r.program());
                r.processor.getStateInformation (state);
            }

            Rig reopened;   // a reopened project mounts the Device again with the same values: still nothing re-applies
            reopened.processor.setStateInformation (state.getData(), (int) state.getSize());
            load (reopened, program);
            expect (reopened.hostValue ("fx1_bypass") > 0.5f, "still bypassed after the reopen");
            expectEquals (reopened.processor.devicePosition ("effect", 1), 3, "still at 3 after the reopen");

            reply (reopened, program);   // a new reply that writes the Device again, same values: they apply
            expect (reopened.hostValue ("fx1_bypass") < 0.5f, "a new reply re-applies the Device's settings");
        }

        // Through RequestController and a replay, as a person asking twice would: each request is a new reply that re-sends the Device.
        const auto spokenRig = [delayWith] (const juce::String& request, const juce::String& settings)
        {
            const auto patchText = "dly = Device(\"effect\", 1, [], \"Delay\", null, " + settings + ")\n";
            return std::make_unique<Rig> ([request, patchText] (const juce::String& asked)
            {
                transport::StoredMessage m;
                m.content = patchText;
                m.ended = true;
                return asked == request ? std::optional<transport::StoredMessage> (m) : std::nullopt;
            });
        };
        const auto ask = [this] (Rig& r, const juce::String& request)
        {
            r.statuses.clear();
            r.controller->setMode (RequestController::Mode::replay);
            r.controller->build (request);
            expect (r.waitForEnd(), "the reply to \"" + request + "\" ended");
            formtest::fmPump();
            r.panel.flushForTesting();
        };

        beginTest ("repeated spoken bypass applies after a click");
        {
            auto r = spokenRig ("bypass the delay", "{bypass: true}");
            load (*r, delayWith ("{}"));
            ask (*r, "bypass the delay");
            expect (r->hostValue ("fx1_bypass") > 0.5f, "the first request bypasses the delay");

            if (auto* b = buttonIn (deviceIn (*r, "dly"), "Bypass"))
                b->triggerClick();   // the person brings it back with the header switch

            formtest::fmPump();
            expect (r->hostValue ("fx1_bypass") < 0.5f, "the click un-bypasses it");

            ask (*r, "bypass the delay");   // the same words, the same {bypass: true}
            expect (r->hostValue ("fx1_bypass") > 0.5f, "asked again, it bypasses again");
        }

        beginTest ("repeated spoken move applies after a click");
        {
            auto r = spokenRig ("move the delay up", "{position: 3}");
            load (*r, delayWith ("{}"));   // pads 1, synth 1 2, the bass 3, the delay 4
            ask (*r, "move the delay up");
            expectEquals (r->processor.devicePosition ("effect", 1), 3, "the first request moves it to 3");

            if (auto* b = buttonIn (deviceIn (*r, "dly"), "Down"))
                b->triggerClick();

            formtest::fmPump();
            expectEquals (r->processor.devicePosition ("effect", 1), 4, "the person's Down click puts it back at 4");

            ask (*r, "move the delay up");
            expectEquals (r->processor.devicePosition ("effect", 1), 3, "asked again, it moves to 3 again");
        }

        beginTest ("remove closes the gap");
        {
            SixteenProcessor p;
            sixteen::SixteenTools t ([] (int, int) { return true; }, kitManifest(), {}, {}, p.toolRackHost());
            p.setDeviceActive ("synth", 2, true);
            p.setDeviceActive ("effect", 1, true);   // pads 1, synth1 2, synth2 3, fx1 4
            p.getEngine().rebuildConnections();
            expectEquals (p.effectSource (1).name, juce::String ("Synth 2"), "the effect hears the device above it");

            GestureLog log (p);
            expect (callTool (t, "remove_device", R"({"device": "synth2"})").ok);
            expect (p.devicePosition ("pads", 1) == 1 && p.devicePosition ("synth", 1) == 2, "the devices above keep their places");
            expectEquals (p.devicePosition ("effect", 1), 3, "the device after it moves up one");
            expect (log.began.contains ("fx1_position") && ! log.began.contains ("synth1_position"), "only the later device's position is written");
            p.getEngine().rebuildConnections();
            expectEquals (p.effectSource (1).name, juce::String ("Synth 1"), "and the routing follows: it now hears synth 1");
        }

        beginTest ("prompt pairs position with root order");
        {
            Rig r;
            const auto prompt = sixteenSystemPrompt (r.registry, kitManifest());
            const auto sentenceWith = [&prompt] (const juce::String& needle)
            {
                const auto at = prompt.indexOf (needle);
                return at < 0 ? juce::String() : prompt.substring (prompt.substring (0, at).lastIndexOf (". ") + 2).upToFirstOccurrenceOf (". ", false, false);
            };
            const auto move = sentenceWith ("To move a device");
            expect (move.contains ("{position:") && move.contains ("root"), "a spoken move sets position and moves the Device in root: " + move);
            const auto under = sentenceWith ("directly under the device it serves");
            expect (under.contains ("position"), "an effect placed under its source sets position to match: " + under);
            expect (prompt.contains ("write only the statements you change"), "edit mode: only changed statements");
            expect (prompt.contains ("re-applies its settings"), "a re-sent Device re-applies its settings");
        }
    }

    void savedState()
    {
        beginTest ("panel source survives save and restore");
        {
            const auto source = fixture();
            SixteenProcessor saved;
            saved.setPanelSource (source);
            juce::MemoryBlock state;
            saved.getStateInformation (state);

            SixteenProcessor reopened;
            reopened.setStateInformation (state.getData(), (int) state.getSize());
            expectEquals (reopened.panelSource(), source);

            const auto tree = juce::ValueTree::readFromData (state.getData(), state.getSize());
            expectEquals (tree.getChildWithName (dspcore::savedstate::panel)["source"].toString(), source, "the Panel node's source");

            SixteenProcessor blank;
            juce::MemoryBlock blankState;
            blank.getStateInformation (blankState);
            reopened.setStateInformation (blankState.getData(), (int) blankState.getSize());
            expect (reopened.panelSource().isEmpty(), "a state without a panel restores none");

            juce::MemoryBlock noPanel;
            {
                auto older = juce::ValueTree::readFromData (state.getData(), state.getSize());
                older.removeChild (older.getChildWithName (dspcore::savedstate::panel), nullptr);
                juce::MemoryOutputStream out (noPanel, false);
                older.writeToStream (out);
            }
            reopened.setPanelSource (source);
            reopened.setStateInformation (noPanel.getData(), (int) noPanel.getSize());
            expect (reopened.panelSource().isEmpty(), "a state with no Panel node restores none");
        }
    }
};

static RequestTests requestTests;
