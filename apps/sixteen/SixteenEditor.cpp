#include "SixteenEditor.h"
#include "AnalysisFeed.h"
#include "RackOrder.h"
#include "SixteenProcessor.h"
#include "SixteenPrompt.h"

#include <SixteenKitData.h>

using Mode = sixteen::RequestController::Mode;
using Kind = sixteen::RequestController::Status::Kind;

namespace
{
    juce::var kitManifest()
    {
        int size = 0;
        const auto* json = SixteenKitData::getNamedResource ("manifest_json", size);
        return juce::JSON::parse (juce::String::fromUTF8 (json, size));
    }

    /** The kit's sound names by pad, 1 to 16 (index 0 unused), as a pad reads them ("Kick deep"). */
    std::array<juce::String, 17> padSoundNames()
    {
        std::array<juce::String, 17> names;
        const auto manifest = kitManifest();   // held: getArray() points into it, so a temporary here would dangle

        if (const auto* files = manifest["files"].getArray())
            for (const auto& file : *files)
                if (const auto pad = file["pad"]; ! pad.isVoid() && (int) pad >= 0 && (int) pad < 16)
                    names[(size_t) (int) pad + 1] = openui::audio::kitDisplayName (file["name"].toString());

        return names;
    }
}

SixteenEditor::SixteenEditor (SixteenProcessor& p) : SixteenEditor (p, productionSeams (p)) {}

SixteenEditor::SixteenEditor (SixteenProcessor& p, Seams s)
    : AudioProcessorEditor (p), owner (p), seams (std::move (s)), keys (seams.keyFolder),
      services (makeServices()),
      waveformServices (makeWaveformServices()),
      deviceServices (makeDeviceServices()),
      keyboardServices (makeKeyboardServices()),
      scopeServices (makeScopeServices()),
      knobServices { [&p] (const juce::String& id) { return p.unusedReason (id); } },
      tools ([&p] (int note, int velocity) { return p.getEngine().postNote (note, velocity); }, kitManifest(),
             [&p] (int pad, const std::array<int, 16>& velocities) { return p.setToolPattern (pad, velocities); },
             p.toolSampleHost(), p.toolRackHost(), p.toolLoudnessHost()),
      panelView (registerAll (registry, services, waveformServices, deviceServices, keyboardServices, scopeServices, knobServices), {}, tools),
      bridge (p, panelView),
      controller (panelView, p, [this] { return sixteenSystemPrompt (registry, kitManifest()); },
                  [this] (const sixteen::RequestController::Status& status) { statusChanged (status); }, seams.recordings),
      master (p.parameters()),
      rack (p.toolRackHost())
{
    if (seams.environment == nullptr)
        seams.environment = [] (const juce::String&) { return juce::String(); };

    controller.setTransportConfig (liveConfigNow());

    if (seams.recordingsFolder != juce::File())
        controller.setRecordingsFolder (seams.recordingsFolder);

    controller.setMode (controller.liveAvailable() ? Mode::live : Mode::replay);

    if (seams.padKeysActive)
    {
        // A laptop key plays its pad and lights it, as a click would.
        padKeys = std::make_unique<sixteen::PadKeys> ([this] (int note, int velocity)
        {
            if (seams.post != nullptr)
                seams.post (note, velocity);

            const auto pad = note - sixteen::noteForPad (1) + 1;

            if (pad >= 1 && pad <= 16)
                flashing[(size_t) pad - 1] = false;   // a held key's light is the key's, whatever a flash was doing

            activity.set (pad, velocity > 0);
        });
        setWantsKeyboardFocus (true);
    }

    bridge.addReadOnly (sixteen::analysisNames());
    bridge.addReadOnly (sixteen::sampleSecondsNames());
    tempo = owner.parameters().getRawParameterValue ("seq_tempo");

    // The mockups put the generated controls straight on the window's ground, not on a card.
    panelView.setColour (juce::ResizableWindow::backgroundColourId, openui::theme::tokensFor (panelView.theme()).ground);

    strip.setLive (controller.mode() == Mode::live);
    strip.onLive = [this] { chooseLive(); };
    strip.onReplay = [this] { controller.setMode (Mode::replay); strip.setLive (false); };
    strip.onKey = [this] { showKeyPanel(); };
    bar.onBuild = [this] (const juce::String& request) { build (request); };
    bar.onCancel = [this] { controller.cancel(); };
    empty.onSuggestion = [this] (const juce::String& request)
    {
        bar.field().setText (request, false);
        build (request);
    };

    empty.setSuggestions (sixteen::bundledRequests());   // every bundled recording, so Replay has an answer for each key
    slotRow.onPrefill = [this] (const juce::String& text) { prefill (text); };

    addAndMakeVisible (strip);
    addAndMakeVisible (panelView);
    addAndMakeVisible (empty);
    addChildComponent (signalPathCard);
    addChildComponent (master);
    slotRow.setSize (0, sixteen::ui::EmptySlot::height);
    panelView.setFooter (&slotRow, slotGap);   // inside the panel's scrolling content, after its last card (hidden until a rack shows)
    addChildComponent (words);
    addAndMakeVisible (bar);

    setResizeLimits (initialWidth, initialHeight, 4096, 4096);
    setResizable (true, true);   // after the children: the corner resizer stays on top
    setSize (initialWidth, initialHeight);

    // The counters exist before a saved panel is drawn, so a Progress on $pads_seconds_left never starts with no value.
    sixteen::publishSampleSeconds (bridge, owner.sampleSecondsUsed());
    sixteen::publishAnalysis (bridge, owner.latestReadout());   // and the meters and spectrum, so a restored Meter never starts with no value

    // A saved panel comes back with the project, with no model call (CLAUDE.md 4.2, saved state).
    seenHostRestores = owner.hostRestoreCount();

    if (const auto saved = owner.panelSource(); saved.isNotEmpty())
        controller.restore (saved);

    for (int i = 0; i < 16; ++i)   // a reopened window does not flash for hits that came before it
        seenPadHits[(size_t) i] = owner.getEngine().padHitCount (i);

    timerCallback();
    startTimerHz (30);
}

// A key still held when the editor goes away must not leave its pad stuck on.
SixteenEditor::~SixteenEditor()
{
    closing = true;   // before the Panel's Devices are destroyed: closing a window must not take devices off the rack
    stopTimer();

    if (padKeys != nullptr)
        padKeys->releaseAll();
}

SixteenEditor::Seams SixteenEditor::productionSeams (SixteenProcessor& p)
{
    return { p.wrapperType == juce::AudioProcessor::wrapperType_Standalone,
             [] { return dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr; },
             [&p] (int note, int velocity) { p.getEngine().postNote (note, velocity); },
             [&p] (int note, int velocity, int channel) { p.getEngine().postNote (note, velocity, channel); },
             {},                       // built from the saved key and the environment
             sixteen::findRecording,
             {},
             openui::transport::processEnvironment,
             sixteen::KeyStore::defaultFolder() };
}

const openui::render::ComponentRegistry& SixteenEditor::registerAll (openui::render::ComponentRegistry& r, openui::audio::PadServices& s, openui::audio::WaveformServices& w,
                                                                                      openui::audio::DeviceServices& d,
                                                                                      openui::audio::KeyboardServices& k, openui::audio::ScopeServices& sc,
                                                                                      openui::audio::KnobServices& kn)
{
    openui::render::registerStandardComponents (r);
    openui::audio::registerPadComponents (r, s);
    openui::audio::registerKnob (r, kn);
    openui::audio::registerProgress (r);
    openui::audio::registerCardTitle (r);
    openui::audio::registerWaveform (r, w);
    openui::audio::registerDevice (r, d);
    openui::audio::registerKeyboard (r, k);
    openui::audio::registerScope (r, sc);
    openui::audio::registerMeter (r);
    openui::audio::registerSpectrum (r);
    openui::audio::registerLoudnessMeter (r);
    return r;
}

// Runs while `services` is being built: it only captures what is already constructed (seams, activity) or is called later
// (the controller, from a reconcile pass, after the constructor).
openui::audio::PadServices SixteenEditor::makeServices()
{
    openui::audio::PadServices s;
    s.post = [this] (int note, int velocity) { if (seams.post != nullptr) seams.post (note, velocity); };
    s.soundName = [names = padSoundNames()] (int pad) { return pad >= 1 && pad <= 16 ? names[(size_t) pad] : juce::String(); };
    s.activity = &activity;
    s.onPadsShown = [this] (int shown) { controller.setPadsShown (shown); };
    return s;
}

/** A library sample's WAV bytes by manifest name, from the embedded kit and loops (the same resources the engine plays). */
openui::audio::WaveformServices SixteenEditor::makeWaveformServices()
{
    openui::audio::WaveformServices w;
    w.sampleBytes = [] (const juce::String& name)
    {
        int size = 0;
        const auto* data = SixteenKitData::getNamedResource ((name + "_wav").toRawUTF8(), size);
        return data != nullptr ? juce::MemoryBlock (data, (size_t) size) : juce::MemoryBlock();
    };
    return w;
}

// The Devices' hand on the rack. A Device that is destroyed because the window closed, or because a host restore swapped the
// panel, leaves its slot as it was (`closing`, `restoringPanel`).
openui::audio::DeviceServices SixteenEditor::makeDeviceServices()
{
    openui::audio::DeviceServices d;
    d.setActive = [this] (juce::String kind, int slot, bool on)
    {
        if (on)
            panelDevices.insert ({ kind, slot });
        else
            panelDevices.erase ({ kind, slot });

        if (on || ! (closing || restoringPanel))
            owner.setDeviceActive (kind, slot, on);
    };
    d.setEffectType = [this] (int slot, juce::String type) { return owner.setDeviceEffectType (slot, type); };
    d.position = [this] (juce::String kind, int slot) { return owner.devicePosition (kind, slot); };
    d.applyStartingSettings = [this] (juce::String kind, int slot, const juce::var& settings) { return owner.applyStartingSettings (kind, slot, settings); };
    d.removed = [this] (juce::String kind, int slot) { return owner.isDeviceRemoved (kind, slot); };
    d.applySettingChanges = [this] (juce::String kind, int slot, const juce::var& settings) { return owner.applySettingChanges (kind, slot, settings); };
    d.move = [this] (juce::String kind, int slot, int position)
    {
        owner.moveDevice (kind, slot, position);
        keepCardsInRackOrder();   // a header key is clicked outside any reconcile pass: the cards move at once
    };
    d.remove = [this] (juce::String kind, int slot) { owner.removeDevice (kind, slot); };
    d.source = [this] (int slot)
    {
        const auto s = owner.effectSource (slot);
        return openui::audio::DeviceServices::Source { s.kind, s.slot, s.preFilter, s.name, s.silence };
    };
    d.prefill = [this] (juce::String text) { prefill (text); };
    return d;
}

// A Keyboard's keys go to the engine's note queue on their synth's channel, never to a MIDI buffer: the same post a Pad uses.
openui::audio::KeyboardServices SixteenEditor::makeKeyboardServices()
{
    openui::audio::KeyboardServices k;
    k.post = [this] (int note, int velocity, int channel) { if (seams.postOnChannel != nullptr) seams.postOnChannel (note, velocity, channel); };
    return k;
}

// The scope shows the copy of the output the processor's own drain made: nothing is added to the audio thread.
openui::audio::ScopeServices SixteenEditor::makeScopeServices()
{
    openui::audio::ScopeServices sc;
    sc.copySamples = [this] (float* dest, int n) { owner.copyScope (dest, n); };
    return sc;
}

void SixteenEditor::build (const juce::String& request)  { controller.build (request); }

// The Change key and the empty slot's menu (decision 024): the text goes in the field with the cursor at its end; nothing is sent.
void SixteenEditor::prefill (const juce::String& text)
{
    auto& field = bar.field();
    field.setText (text, false);
    field.setCaretPosition (text.length());

    if (isShowing())
        field.grabKeyboardFocus();
}

// Live needs a key; without one the mode stays Replay and the strip says why, in the controller's words. The key is read
// again first: another window (the Standalone, another plugin) may have saved or removed it since (review I4).
void SixteenEditor::chooseLive()
{
    controller.setTransportConfig (liveConfigNow());

    if (! controller.liveAvailable())
    {
        controller.setMode (Mode::replay);
        strip.setLive (false);
        strip.setStatus (strip.isStreaming(), controller.liveUnavailableReason());
        return;
    }

    controller.setMode (Mode::live);
    strip.setLive (true);
}

// The key call-out sits inside the window (a child of the editor, not a desktop window), which a plugin host needs.
void SixteenEditor::showKeyPanel()
{
    keyChanged (false);   // pick up a key another window saved or removed (review I4); never turns Live on by itself
    auto content = makeKeyPanel();
    juce::CallOutBox::launchAsynchronously (std::move (content), getLocalArea (&strip, strip.apiKeyButton().getBounds()), this);
}

std::unique_ptr<sixteen::ui::KeyPanel> SixteenEditor::makeKeyPanel()
{
    auto panel = std::make_unique<sixteen::ui::KeyPanel>();
    auto* shown = panel.get();   // the panel owns these callbacks: they never outlive it
    const auto showAfter = [this, shown] (bool ok, const char* failure)
    {
        auto state = keyState();

        if (! ok)
            state.saved = failure;   // the file's folder is named on the line below

        shown->show (state);
    };
    panel->onSave = [this, showAfter] (const juce::String& key)
    {
        const auto ok = keys.save (key);
        keyChanged (ok);
        showAfter (ok, "Couldn't save the key.");
    };
    panel->onRemove = [this, showAfter]
    {
        const auto ok = keys.remove();
        keyChanged (false);
        showAfter (ok, "Couldn't remove the saved key.");
    };
    panel->show (keyState());
    return panel;
}

sixteen::ui::KeyPanel::State SixteenEditor::keyState() const
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    return { seams.environment ("SIXTEEN_API_KEY").trim().isNotEmpty(),
             sixteen::KeyStore::describe (keys.load()),
             keys.file().getFullPathName().replace (home, "~") };
}

std::optional<openui::transport::TransportConfig> SixteenEditor::liveConfigNow() const
{
    if (seams.liveConfig != nullptr)
        return seams.liveConfig();

    juce::String whyNot;   // the controller keeps its own words for this
    return openui::transport::configFrom (keys.load(), seams.environment, whyNot);
}

// A saved key turns Live on at once; a removed one turns it off unless the environment still has a key. A request running keeps
// the config it started with.
void SixteenEditor::keyChanged (bool saved)
{
    const auto oldReason = controller.liveUnavailableReason();
    controller.setTransportConfig (liveConfigNow());

    if (! controller.liveAvailable())
    {
        controller.setMode (Mode::replay);
        strip.setLive (false);
        return;
    }

    if (oldReason.isNotEmpty() && strip.statusText() == oldReason)
        strip.setStatus (strip.isStreaming(), "Idle");   // the no-key message no longer holds

    if (saved)
        chooseLive();
}

// May run inside a reconcile pass (RequestController R12): labels and indicators only, never the controller or the Panel.
void SixteenEditor::statusChanged (const sixteen::RequestController::Status& status)
{
    strip.setStatus (status.kind == Kind::streaming, status.message);

    // The model's words (Task 12c): the finished reply's, until the next request starts or another panel is shown.
    if (status.kind == Kind::done)
        showWords (sixteen::replyWords (controller.reply()));
    else if (status.kind == Kind::streaming || status.kind == Kind::restored || status.kind == Kind::cleared)
        showWords ({});

    hasProgram = (hasProgram || status.kind == Kind::streaming || status.kind == Kind::done || status.kind == Kind::restored)
                 && status.kind != Kind::cleared;

    // A request that fails before its first text leaves nothing to show: bring the empty state back (R/I3). The error is
    // reported from a posted callback, never inside a reconcile pass, so reading the program text here is safe.
    if (status.kind == Kind::error && panelView.runtime().programText().isEmpty())
        hasProgram = false;

    empty.setVisible (! hasProgram);
}

// A change relays the window out; the words only change as a request starts or ends, never inside a reconcile pass.
void SixteenEditor::showWords (const juce::String& text)
{
    if (text == words.text())
        return;

    words.setText (text);
    resized();
}

// 30 Hz: the tempo, the OUT meter and the analysis variables, all from the processor's latest drain (lock-free for audio).
void SixteenEditor::timerCallback()
{
    // The host restored a saved state while this window is open (a project or preset load): show its panel.
    // A saved state with no panel clears the one shown.
    if (const auto restores = owner.hostRestoreCount(); restores != seenHostRestores)
    {
        seenHostRestores = restores;
        restoringPanel = true;
        controller.restore (owner.panelSource());
        panelView.flushForTesting();   // reconcile now (Panel::end only marks it dirty), so the flag covers the pass that swaps the Devices
        restoringPanel = false;
    }

    if (tempo != nullptr)
        strip.setTempo (tempo->load());

    flashPlayedPads();

    const auto readout = owner.latestReadout();
    strip.setMeter (readout.peakDb[0], readout.peakDb[1]);
    master.setMeter (readout.peakDb[0], readout.peakDb[1]);
    sixteen::publishAnalysis (bridge, readout);
    sixteen::publishSampleSeconds (bridge, owner.sampleSecondsUsed());
    refreshRack();
    keepCardsInRackOrder();   // a spoken position edit moves a device inside a reconcile pass; its card follows here
}

/** CLAUDE.md 4.3, audio follows the order shown (Tarik: "cards move too"): when root's Device cards are out of rack order, a
    host patch re-sorts them, so the saved panel source matches the screen. Message thread, never inside a reconcile pass. */
void SixteenEditor::keepCardsInRackOrder()
{
    if (panelDevices.size() < 2)   // ponytail: lexes the program each tick while a rack shows; cache on programText if it ever shows in a profile
        return;

    const auto patch = sixteen::rackOrderPatch (panelView.runtime().programText(), [this] (const juce::String& name)
    {
        const auto* d = dynamic_cast<openui::audio::Device*> (panelView.reconciler().find (name));
        return d != nullptr && d->isOn() ? owner.devicePosition (d->kindName(), d->slotNumber()) : 0;
    });

    if (patch.isNotEmpty())
        controller.applyHostPatch (patch);
}

/** The right column and the empty slot, from the engine's rack and routing (decision 024), never from the program. Polled here on
    the message thread: a move, a type, a bypass or an arrival changes them as surely as a rebuild of the connections does. */
void SixteenEditor::refreshRack()
{
    const auto devices = rack.devices != nullptr ? rack.devices() : std::vector<sixteen::RackDevice>();
    const auto inUse = sixteen::slotsInUse (devices);
    signalPathCard.refresh (devices, owner.getEngine().routingDiagnostics());
    master.setSlotsInUse (inUse);
    slotRow.setRack (devices);

    const auto shown = hasProgram && ! panelDevices.empty();   // the pads screen (2-pads) has no right column; a rack (4-rack) does
    const auto slotWanted = shown && inUse < sixteen::totalSlots;

    if (slotWanted != slotRow.isVisible())
    {
        slotRow.setVisible (slotWanted);
        panelView.setFooter (&slotRow, slotGap);   // the Panel lays its content out again, the row after the last card
    }

    if (shown != rackShown || (shown && signalPathCard.getHeight() != signalPathCard.preferredHeight (rackColumnWidth)))
    {
        rackShown = shown;
        resized();
    }
}

/** A pad whose hit count moved since the last tick (the sequencer, a MIDI note or a key played it) lights; the first tick with
    no new hit darkens it again (the Pad itself stays lit for its minimum time). A pad already held by a key is left alone, and a
    key pressed during a flash takes the light over (see the pad-key callback). */
void SixteenEditor::flashPlayedPads()
{
    const auto& engine = owner.getEngine();

    for (int i = 0; i < 16; ++i)
    {
        const auto hits = engine.padHitCount (i);
        const auto moved = hits != seenPadHits[(size_t) i];
        seenPadHits[(size_t) i] = hits;

        if (moved && ! activity.isDown (i + 1))
        {
            flashing[(size_t) i] = true;
            activity.set (i + 1, true);
        }
        else if (! moved && flashing[(size_t) i])
        {
            flashing[(size_t) i] = false;
            activity.set (i + 1, false);
        }
    }
}

void SixteenEditor::paint (juce::Graphics& g)
{
    g.fillAll (openui::theme::themeOf (*this).ground);
}

void SixteenEditor::resized()
{
    auto area = getLocalBounds();
    strip.setBounds (area.removeFromTop (sixteen::ui::StatusStrip::height));
    bar.setBounds (area.removeFromBottom (sixteen::ui::RequestBar::height));
    auto middle = area.reduced (panelPadX, panelPadY);

    if (words.isVisible())
    {
        words.setBounds (middle.removeFromBottom (words.preferredHeight (middle.getWidth())));
        middle.removeFromBottom (wordsGap);
    }

    empty.setBounds (middle);
    signalPathCard.setVisible (rackShown);
    master.setVisible (rackShown);

    if (rackShown)
    {
        auto column = middle.removeFromRight (rackColumnWidth);
        middle.removeFromRight (rackColumnGap);
        signalPathCard.setBounds (column.removeFromTop (signalPathCard.preferredHeight (column.getWidth())));
        column.removeFromTop (cardGap);
        master.setBounds (column);
    }

    panelView.setBounds (middle);   // the empty-slot row is the Panel's footer, inside its scrolling content
}

bool SixteenEditor::padKeysCanHandleKeys() const
{
    return padKeys != nullptr && ! (seams.textFieldHasFocus && seams.textFieldHasFocus());
}

// Escape cancels a request that is streaming; otherwise it goes on to the host. The field's own Escape arrives through
// RequestBar::onCancel, and an open Select or Modal in the Panel takes Escape before it reaches here.
bool SixteenEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::escapeKey) && strip.isStreaming())
    {
        controller.cancel();
        return true;
    }

    return padKeysCanHandleKeys() && padKeys->keyPressed (key);
}

bool SixteenEditor::keyStateChanged (bool)
{
    if (padKeys != nullptr)
        padKeys->keyStateChanged();

    return false;   // never consume: other components still see the key state
}

void SixteenEditor::focusLost (FocusChangeType)
{
    if (padKeys != nullptr)
        padKeys->releaseAll();
}

// JUCE calls this when focus enters or leaves the editor's subtree (hasKeyboardFocus (true) flips). The case it covers:
// a child (the request field, a Panel control) holds the focus and the focus then leaves the window, where the editor's
// own focusLost does not run (part 0 Task 2 minor). A move from the editor to a child runs focusLost instead, and a
// key-up in a TextEditor bubbles to keyStateChanged here, so neither leaves a pad on.
void SixteenEditor::focusOfChildComponentChanged (FocusChangeType cause)
{
    focusLost (cause);
}

// Only with a real window: grabbing focus on an editor with no peer does nothing useful.
void SixteenEditor::grabFocusIfShown()
{
    if (padKeys != nullptr && isShowing() && getPeer() != nullptr)
        grabKeyboardFocus();
}

void SixteenEditor::parentHierarchyChanged() { grabFocusIfShown(); }
void SixteenEditor::visibilityChanged() { grabFocusIfShown(); }
