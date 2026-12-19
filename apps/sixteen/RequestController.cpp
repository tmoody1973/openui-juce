#include "RequestController.h"
#include "SixteenProcessor.h"

namespace sixteen
{
    namespace
    {
        constexpr auto library = "sixteen@0.8.0";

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
            // No stopRunning(): a running reply is untouched, and so is its status (reporting Idle would clear the indicator).
            if (! running)
                report (Status::Kind::idle, "Type a request first, or use the suggestion.");

            return;
        }

        stopRunning();

        // With a program shown the request is an edit (S1, spec/prompt.md 6.4): the model gets the program and answers with a
        // patch, in a replay as in a live reply. The program is read after stopRunning(), so a half patch is already rolled back.
        base = panel.runtime().programText();
        editing = base.trim().isNotEmpty();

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
        client->send (systemPrompt != nullptr ? systemPrompt() : juce::String(),
                      editing ? text + "\n\nCurrent program:\n```openui\n" + base + "\n```" : text);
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

        stopRunning();

        if (stored.content.trim().isEmpty())
        {
            // Nothing saved: the screen must match what the next save will write, so the panel goes back to empty.
            panel.push ("\n");
            panel.end();
            processor.setPanelSource ({});
            report (Status::Kind::cleared, "Idle");
            return;
        }

        panel.push (stored.content);
        panel.end();
        processor.setPanelSource (storedMessage);
        report (Status::Kind::restored, "Restored");
    }

    void RequestController::applyHostPatch (const juce::String& patch)
    {
        if (running || panel.isStreaming() || panel.runtime().programText().isEmpty())
            return;

        panel.applyPatch (patch);
        processor.setPanelSource (panelSourceNow (openui::transport::parseStoredMessage (processor.panelSource()).context));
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
        abandonPatch();
    }

    void RequestController::begin (const juce::String& text)
    {
        running = true;
        processor.beginReply();   // a new reply: the Devices it writes re-apply their spoken edits when it ends

        if (editing)
        {
            patching = true;
            panel.beginPatch();
        }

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

        if (patching)
            panel.pushPatch (text);
        else
            panel.push (text);   // after end(), the first push starts a new program
    }

    void RequestController::onLiveDone()
    {
        if (! running)
            return;

        running = false;
        processor.replyWroteDevices (received);   // before the panel ends, so each Device it wrote applies once, when it settles
        finishPanel();

        juce::DynamicObject::Ptr context = new juce::DynamicObject();
        context->setProperty ("request", request);
        context->setProperty ("model", model);
        context->setProperty ("firstTextMs", firstTextMs < 0 ? juce::var() : juce::var (juce::roundToInt (firstTextMs)));
        context->setProperty ("totalMs", juce::roundToInt (nowMs() - startMs));

        const auto stored = openui::transport::writeStoredMessage (received, juce::var (context.get()), library);
        const auto notSaved = saveRecording (stored);
        processor.setPanelSource (editing ? panelSourceNow (juce::var (context.get())) : stored);   // an edit saves the merged program, not the patch
        report (Status::Kind::done, notSaved.isEmpty() ? juce::String ("Done") : "Done. The reply was not saved: " + notSaved);
    }

    void RequestController::onReplayDone()
    {
        if (! running)
            return;

        running = false;
        processor.replyWroteDevices (received);
        finishPanel();
        processor.setPanelSource (editing ? panelSourceNow (replaying.context)
                                          : openui::transport::writeStoredMessage (replaying.content, replaying.context, library));
        report (Status::Kind::done, "Done");
    }

    void RequestController::onError (const juce::String& plain)
    {
        if (! running)
            return;

        running = false;
        abandonPatch();   // a fresh program keeps what arrived; a patch is dropped whole
        report (Status::Kind::error, plain);
    }

    void RequestController::finishPanel()
    {
        if (std::exchange (patching, false))
            panel.endPatch();
        else if (panel.isStreaming())
            panel.end();
    }

    /** A patch cut short (new request, Cancel, error) is dropped whole: the panel goes back to the last complete program, so the
        next request edits that and never a half-merged one. Showing `base` again changes no state and keeps each component.
        A fresh program is cut short as before: finishPanel() keeps what arrived. */
    void RequestController::abandonPatch()
    {
        if (std::exchange (patching, false))
        {
            panel.push (base);   // ends the patch (merging the half), then replaces it with the program the patch started from
            panel.end();
        }
        else
            finishPanel();
    }

    juce::String RequestController::panelSourceNow (const juce::var& context) const
    {
        return openui::transport::writeStoredMessage (panel.runtime().programText(), context, library);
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
