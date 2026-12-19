#pragma once

#include "Recordings.h"

#include <memory>
#include <optional>

class SixteenProcessor;

namespace sixteen
{
    /** Turns one typed request into a streamed panel: live through the stream client, or replayed offline from a recording.
        Message thread only. A new request stops the one running, ends the old program and starts a new one; text reaches the
        Panel only here, on the message thread. Destroying the controller stops everything: no callback runs afterwards. */
    class RequestController final
    {
    public:
        enum class Mode { live, replay };

        struct Status
        {
            enum class Kind { idle, streaming, done, error, restored, cleared } kind = Kind::idle;
            int padsShown = 0;
            juce::String message;   // "Idle", "Streaming", "Streaming, <n> of 16 pads", "Done", "Restored", or the error
        };

        using Recordings = std::function<std::optional<openui::transport::StoredMessage> (const juce::String& request)>;

        /** The live config comes from the environment (configFromEnvironment); the mode starts live when it is there, else
            replay. `panel`, `processor` and the callbacks must outlive the controller. onStatus may run inside a reconcile
            pass (setPadsShown is called from PadServices::onPadsShown); it must not call back into this controller or the
            Panel. */
        RequestController (openui::render::Panel& panel, SixteenProcessor& processor, std::function<juce::String()> systemPrompt,
                           std::function<void (const Status&)> onStatus, Recordings recordings = findRecording);
        ~RequestController();

        /** Replaces the live config (nothing: Live is unavailable). The request running keeps its own. */
        void setTransportConfig (std::optional<openui::transport::TransportConfig>);

        /** Where live replies are saved; default userApplicationDataDirectory/Sixteen/recordings. */
        void setRecordingsFolder (juce::File);

        void setMode (Mode m)  { currentMode = m; }
        Mode mode() const      { return currentMode; }
        bool liveAvailable() const  { return config.has_value(); }

        /** Why Live is unavailable, as the person reads it ("No key set. ..."); empty while it is available. */
        juce::String liveUnavailableReason() const  { return liveAvailable() ? juce::String() : liveWhyNot; }

        void build (const juce::String& request);

        /** Stops the request running and reports Idle. A fresh program keeps what arrived; an edit's patch is dropped whole and the
            panel returns to the last complete program. Does nothing when nothing runs. */
        void cancel();

        /** Shows a saved panel (a stored message, as SixteenProcessor::panelSource keeps it) and reports Restored. A saved
            state with no panel clears the panel instead and reports Cleared (the window shows its empty state again). */
        void restore (const juce::String& storedMessage);

        /** A host-side edit of the program shown (the rack's card order, RackOrder.h): merged by statement name as a patch and
            saved with the panel, so the saved source matches the screen. Does nothing while a request runs or with no program. */
        void applyHostPatch (const juce::String& patch);

        /** The last request's reply as it arrived so far (all of it once Done): statements and any words around them. */
        const juce::String& reply() const  { return received; }

        /** From PadServices::onPadsShown, inside a reconcile pass: records the count and reports it while streaming. */
        void setPadsShown (int);

        static constexpr double replayCharsPerSecond = 276.0;   // measured: request 1, live, 2026-12-16 (314 chars in 1142 ms = 275.0 chars/s, rounded to 276)

    private:
        void stopRunning();
        void begin (const juce::String& request);
        void onText (const juce::String&);
        void onLiveDone();
        void onReplayDone();
        void onError (const juce::String&);
        void finishPanel();
        void abandonPatch();
        juce::String panelSourceNow (const juce::var& context) const;
        juce::String saveRecording (const juce::String& storedMessage) const;
        void report (Status::Kind, const juce::String& message);

        openui::render::Panel& panel;
        SixteenProcessor& processor;
        std::function<juce::String()> systemPrompt;
        std::function<void (const Status&)> onStatus;
        Recordings recordings;

        std::optional<openui::transport::TransportConfig> config;
        juce::String liveWhyNot;
        juce::File recordingsFolder;
        Mode currentMode = Mode::replay;

        std::unique_ptr<openui::transport::StreamClient> client;   // only while a live request runs or until the next one
        openui::render::ReplayPlayer replay;
        openui::transport::StoredMessage replaying;

        bool running = false;
        bool editing = false;    // this request edits the program shown: its reply is a patch (S1)
        bool patching = false;   // the panel has a patch open
        juce::String base;       // the program shown when the request started
        int padsShown = 0;
        juce::String request, received, model;
        double startMs = 0, firstTextMs = -1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RequestController)
    };
}
