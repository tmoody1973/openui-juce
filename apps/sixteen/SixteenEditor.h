#pragma once

#include "KeyStore.h"
#include "MasterCard.h"
#include "PadKeys.h"
#include "RequestController.h"
#include "SignalPathPanel.h"
#include "SixteenTools.h"
#include "ui/EmptyPanel.h"
#include "ui/KeyPanel.h"
#include "ui/ReplyWords.h"
#include "ui/RequestBar.h"
#include "ui/StatusStrip.h"

#include <openui_audio/openui_audio.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>

class SixteenProcessor;

/** Sixteen's window (docs/mockups/light/1-empty, 2-pads): the status strip on top, the generated panel in the middle (an
    empty state until a program arrives) and the one request field at the bottom. Enter or Build asks the request
    controller; Escape cancels. In the Standalone app the laptop keys play the pads (see PadKeys.h). Tests construct it
    without ever showing it. */
class SixteenEditor final : public juce::AudioProcessorEditor,
                            private juce::Timer
{
public:
    /** The outside world the editor talks to. Production fills it in; tests replace each part, because real keyboard focus
        and the wrapper type need an on-screen window and a plugin wrapper, and no test may depend on the environment's key. */
    struct Seams
    {
        bool padKeysActive = false;                        // production: the wrapper is the Standalone app
        std::function<bool()> textFieldHasFocus;           // production: a juce::TextEditor holds keyboard focus
        sixteen::PadKeys::Post post;                       // production: Engine::postNote
        /** What an on-screen Keyboard plays: note, velocity and MIDI channel (a synth's is 2 to 4). Production: Engine::postNote with its channel. */
        std::function<void (int note, int velocity, int channel)> postOnChannel;
        /** Live's config, read at open and whenever the saved key changes. Unset: built from the saved key and `environment`. */
        std::function<std::optional<openui::transport::TransportConfig>()> liveConfig;
        sixteen::RequestController::Recordings recordings; // production: sixteen::findRecording; unset: none
        juce::File recordingsFolder;                       // unset: the controller's default
        openui::transport::Environment environment;        // production: the process environment; unset: an empty one
        juce::File keyFolder;                              // where the Key call-out saves; production: KeyStore::defaultFolder(); unset: nowhere
    };

    static constexpr int initialWidth = 960, initialHeight = 640;   // also the minimum
    // docs/mockups/light/1-empty.html: the panel area sits 20 px below the strip and above the bar, 24 px in from the sides.
    static constexpr int panelPadX = 24, panelPadY = 20;
    // docs/mockups/light/4-rack: with a rack, a 218 px right column 18 px from the panel holds the Signal path card and, 11 px under
    // it, the Master card; the empty-slot row sits 9 px under the last card, inside the panel's scrolling content.
    static constexpr int rackColumnWidth = 218, rackColumnGap = 18, cardGap = 11, slotGap = 9;
    static constexpr int wordsGap = 10;   // the model's words sit this far under the panel, above the request bar's padding

    explicit SixteenEditor (SixteenProcessor&);
    SixteenEditor (SixteenProcessor&, Seams);
    ~SixteenEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType) override;
    void focusOfChildComponentChanged (FocusChangeType) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    // What the window is made of, for tests.
    openui::render::Panel& panel()                     { return panelView; }
    sixteen::RequestController& requestController()    { return controller; }
    sixteen::ui::StatusStrip& statusStrip()            { return strip; }
    sixteen::ui::RequestBar& requestBar()              { return bar; }
    sixteen::ui::EmptyPanel& emptyPanel()              { return empty; }
    sixteen::ui::SignalPathPanel& signalPath()         { return signalPathCard; }
    sixteen::ui::MasterCard& masterCard()              { return master; }
    sixteen::ui::EmptySlot& emptySlot()                { return slotRow; }
    sixteen::ui::ReplyWords& replyWords()              { return words; }
    /** What the strip's Key key shows in a CallOutBox, wired to save and remove the key (tests use it without the box). */
    std::unique_ptr<sixteen::ui::KeyPanel> makeKeyPanel();
    openui::audio::PadActivity& padActivity()          { return activity; }
    /** Test seams for the 30 Hz tick: stop the timer, then drive one tick at a time (no sleeping, no race with the timer). */
    void stopTimerForTesting()                         { stopTimer(); }
    void tickForTesting()                              { timerCallback(); }

private:
    static Seams productionSeams (SixteenProcessor&);
    static const openui::render::ComponentRegistry& registerAll (openui::render::ComponentRegistry&, openui::audio::PadServices&, openui::audio::WaveformServices&,
                                                                 openui::audio::DeviceServices&, openui::audio::KeyboardServices&, openui::audio::ScopeServices&,
                                                                 openui::audio::KnobServices&);
    openui::audio::PadServices makeServices();
    static openui::audio::WaveformServices makeWaveformServices();
    openui::audio::DeviceServices makeDeviceServices();
    openui::audio::KeyboardServices makeKeyboardServices();
    openui::audio::ScopeServices makeScopeServices();
    bool padKeysCanHandleKeys() const;
    void grabFocusIfShown();
    void build (const juce::String& request);
    void chooseLive();
    void showKeyPanel();
    sixteen::ui::KeyPanel::State keyState() const;
    std::optional<openui::transport::TransportConfig> liveConfigNow() const;
    void keyChanged (bool saved);
    void statusChanged (const sixteen::RequestController::Status&);
    void timerCallback() override;
    void flashPlayedPads();
    void refreshRack();
    void keepCardsInRackOrder();
    void prefill (const juce::String& text);
    void showWords (const juce::String& text);

    SixteenProcessor& owner;
    Seams seams;
    const sixteen::KeyStore keys;   // the saved key, in seams.keyFolder
    std::unique_ptr<sixteen::PadKeys> padKeys;   // null unless padKeysActive; its posts also light PadActivity

    // Declared in this order, destroyed in reverse: nothing outlives what it references.
    openui::render::ComponentRegistry registry;   // standard components, Pad, PadGrid and Knob
    openui::audio::PadActivity activity;
    openui::audio::PadServices services;
    openui::audio::WaveformServices waveformServices;
    openui::audio::DeviceServices deviceServices;
    openui::audio::KeyboardServices keyboardServices;
    openui::audio::ScopeServices scopeServices;
    openui::audio::KnobServices knobServices;     // asks the processor which effect settings do nothing (decision 024)
    bool closing = false;                         // the window is going away: its Devices leave the rack as they are, not switched off
    bool restoringPanel = false;                  // a host restore's panel swap: the restored rack is the truth, as when closing
    std::set<std::pair<juce::String, int>> panelDevices;   // slots a Device in the panel holds (the panel is a rack); before the Panel: its Devices write it as they go
    sixteen::SixteenTools tools;
    openui::render::Panel panelView;              // light theme
    openui::audio::ParameterBridge bridge;
    sixteen::RequestController controller;
    sixteen::ui::StatusStrip strip;
    sixteen::ui::RequestBar bar;
    sixteen::ui::EmptyPanel empty;
    sixteen::ui::SignalPathPanel signalPathCard;
    sixteen::ui::MasterCard master;
    sixteen::ui::EmptySlot slotRow;
    sixteen::ui::ReplyWords words;                // the last reply's words (Task 12c), under the panel
    sixteen::ui::WindowTips tips { *this, panelView };   // shows the words' tooltip (the whole text when it is cut)
    const sixteen::RackHost rack;                 // the rack list behind list_devices, read for the right column and the empty slot
    bool rackShown = false;                       // the panel holds a Device: the right column shows

    std::atomic<float>* tempo = nullptr;          // seq_tempo's raw value, read on the 30 Hz timer
    std::array<std::uint32_t, 16> seenPadHits {};   // Engine::padHitCount as the timer last saw it, pad 1 at index 0
    std::array<bool, 16> flashing {};               // lit by a hit alone: the next quiet tick darkens it. A key or click clears this
    int seenHostRestores = 0;                     // SixteenProcessor::hostRestoreCount() as last handled
    bool hasProgram = false;                      // a program has started (streaming, done or restored)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenEditor)
};
