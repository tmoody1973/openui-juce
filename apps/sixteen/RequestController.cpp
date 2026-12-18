#include "RequestController.h"
#include "SixteenProcessor.h"

namespace sixteen
{
    namespace
    {
        constexpr auto library = "sixteen@0.7.0";

        double nowMs()  { return juce::Time::getMillisecondCounterHiRes(); }
    }

    RequestController::RequestController (openui::render::Panel& p, SixteenProcessor& proc, std::function<juce::String()> prompt,
                                          std::function<void (const Status&)> status, Recordings lookup)
        : panel (p), processor (proc), systemPrompt (std::move (prompt)), onStatus (std::move (status)), recordings (std::move (lookup)),
          recordingsFolder (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                .getChildFile ("Sixteen").getChildFile ("recordings")),
          replay ([this] (const juce::String& t) { onText (t); }, [this] { onReplayDone(); })
    {
        setTransportConfig (openui::transport::configFromEnvironment (liveWhyNot));
        currentMode = liveAvailable() ? Mode::live : Mode::replay;
    }

    // The stream client goes first (its destructor joins the network thread; a hand-over already posted finds it gone),
    // then the replay timer: no callback reaches this object afterwards.
    RequestController::~RequestController()
    {
        client.reset();
        replay.stop();
    }

    void RequestController::setTransportConfig (std::optional<openui::transport::TransportConfig> c)
    {
        config = std::move (c);

        if (! config && liveWhyNot.isEmpty())
            liveWhyNot = "No key set. Set SIXTEEN_API_KEY and restart Sixteen.";
    }

    void RequestController::setRecordingsFolder (juce::File folder)  { recordingsFolder = std::move (folder); }

    void RequestController::build (const juce::String& requestText)
    {
        const auto text = requestText.trim();

        if (text.isEmpty())
        {
            report (Status::Kind::idle, "Type a request first, or use the suggestion.");   // no stopRunning(): a running reply is untouched
            return;
        }

        stopRunning();

        if (currentMode == Mode::replay)
        {
            auto found = recordings != nullptr ? recordings (text) : std::nullopt;

            if (! found)
            {
                report (Status::Kind::error, "No recording for this request.");
                return;
            }

            replaying = std::move (*found);
            begin (text);
            replay.play (replaying.content, replayCharsPerSecond);
            return;
        }

        if (! config)
        {
            report (Status::Kind::error, liveWhyNot);
            return;
        }

        // A fresh client per request, from the config as it is now; the old one was destroyed in stopRunning().
        client = std::make_unique<openui::transport::StreamClient> (
            *config,
            openui::transport::StreamClient::Events { [this] (const juce::String& t) { onText (t); },
                                                      [this] { onLiveDone(); },
                                                      [this] (const juce::String& e) { onError (e); } },
            [] (std::function<void()> f) { juce::MessageManager::callAsync (std::move (f)); });

        model = config->model;
        begin (text);
        client->send (systemPrompt != nullptr ? systemPrompt() : juce::String(), text);
    }

    void RequestController::cancel()
    {
        if (! running)
            return;

        stopRunning();
        report (Status::Kind::idle, "Idle");
    }

    void RequestController::restore (const juce::String& storedMessage)
    {
        const auto stored = openui::transport::parseStoredMessage (storedMessage);

        if (stored.content.trim().isEmpty())
            return;

        stopRunning();
        panel.push (stored.content);
        panel.end();
        processor.setPanelSource (storedMessage);
        report (Status::Kind::restored, "Restored");
    }

    void RequestController::setPadsShown (int n)
    {
        padsShown = n;

        if (running)
            report (Status::Kind::streaming, {});
    }

    /** Stops the client and the replay (no event from either follows) and ends the old program with what arrived. */
    void RequestController::stopRunning()
    {
        client.reset();
        replay.stop();
        running = false;
        finishPanel();
    }

    void RequestController::begin (const juce::String& text)
    {
        running = true;
        request = text;
        received.clear();
        padsShown = 0;
        startMs = nowMs();
        firstTextMs = -1;
        report (Status::Kind::streaming, {});
    }

    void RequestController::onText (const juce::String& text)
    {
        if (! running)
            return;

        if (firstTextMs < 0)
            firstTextMs = nowMs() - startMs;

        received << text;
        panel.push (text);   // after end(), the first push starts a new program
    }

    void RequestController::onLiveDone()
    {
        if (! running)
            return;

        running = false;
        finishPanel();

        auto* context = new juce::DynamicObject();
        context->setProperty ("request", request);
        context->setProperty ("model", model);
        context->setProperty ("firstTextMs", firstTextMs < 0 ? juce::var() : juce::var (juce::roundToInt (firstTextMs)));
        context->setProperty ("totalMs", juce::roundToInt (nowMs() - startMs));

        const auto stored = openui::transport::writeStoredMessage (received, juce::var (context), library);
        const auto notSaved = saveRecording (stored);
        processor.setPanelSource (stored);
        report (Status::Kind::done, notSaved.isEmpty() ? juce::String ("Done") : "Done. The reply was not saved: " + notSaved);
    }

    void RequestController::onReplayDone()
    {
        if (! running)
            return;

        running = false;
        finishPanel();
        processor.setPanelSource (openui::transport::writeStoredMessage (replaying.content, replaying.context, library));
        report (Status::Kind::done, "Done");
    }

    void RequestController::onError (const juce::String& plain)
    {
        if (! running)
            return;

        running = false;
        finishPanel();   // keeps what arrived
        report (Status::Kind::error, plain);
    }

    void RequestController::finishPanel()
    {
        if (panel.isStreaming())
            panel.end();
    }

    // Empty when saved, else a plain reason with no path in it (it is shown to the person).
    juce::String RequestController::saveRecording (const juce::String& storedMessage) const
    {
        if (recordingsFolder.createDirectory().failed())
            return "could not create the recordings folder";

        const auto file = recordingsFolder.getNonexistentChildFile (juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"), ".openui.txt");
        return file.replaceWithText (storedMessage, false, false, "\n") ? juce::String() : juce::String ("could not write the recording file");
    }

    void RequestController::report (Status::Kind k, const juce::String& message)
    {
        Status s { k, padsShown, message };

        if (k == Status::Kind::streaming)
            s.message = padsShown > 0 ? "Streaming, " + juce::String (padsShown) + " of 16 pads" : juce::String ("Streaming");

        if (onStatus != nullptr)
            onStatus (s);
    }
}
