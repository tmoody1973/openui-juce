#pragma once

#include "PadKeys.h"
#include "RequestController.h"
#include "SixteenTools.h"
#include "ui/EmptyPanel.h"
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
        /** Live's config. Unset: the controller's own, from the environment. */
        std::function<std::optional<openui::transport::TransportConfig>()> liveConfig;
        sixteen::RequestController::Recordings recordings; // production: sixteen::findRecording; unset: none
        juce::File recordingsFolder;                       // unset: the controller's default
    };

    static constexpr int initialWidth = 960, initialHeight = 640;   // also the minimum
    // docs/mockups/light/1-empty.html: the panel area sits 20 px below the strip and above the bar, 24 px in from the sides.
    static constexpr int panelPadX = 24, panelPadY = 20;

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
    void statusChanged (const sixteen::RequestController::Status&);
    void timerCallback() override;
    void flashPlayedPads();

    SixteenProcessor& owner;
    Seams seams;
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
    sixteen::SixteenTools tools;
    openui::render::Panel panelView;              // light theme
    openui::audio::ParameterBridge bridge;
    sixteen::RequestController controller;
    sixteen::ui::StatusStrip strip;
    sixteen::ui::RequestBar bar;
    sixteen::ui::EmptyPanel empty;

    std::atomic<float>* tempo = nullptr;          // seq_tempo's raw value, read on the 30 Hz timer
    std::array<std::uint32_t, 16> seenPadHits {};   // Engine::padHitCount as the timer last saw it, pad 1 at index 0
    std::array<bool, 16> flashing {};               // lit by a hit alone: the next quiet tick darkens it. A key or click clears this
    int seenHostRestores = 0;                     // SixteenProcessor::hostRestoreCount() as last handled
    bool hasProgram = false;                      // a program has started (streaming, done or restored)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SixteenEditor)
};
