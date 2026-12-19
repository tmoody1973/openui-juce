#pragma once

#include "Look.h"

#include <array>
#include <functional>
#include <memory>

namespace sixteen::ui
{
    /** The 48 px strip across the top (docs/mockups/light/1-empty.html `.strip`): the Sixteen lockup, the status square and text,
        the black display (tempo and the OUT meter), the Key key (it opens the key call-out) and the Live | Replay keys. It only shows what it is told; the editor
        decides. Message thread only. */
    class StatusStrip final : public juce::Component
    {
    public:
        static constexpr int height = 48;

        StatusStrip();

        /** The square is filled `accent` while streaming, else a hollow `muted` outline. `text` is shown as given. */
        void setStatus (bool streaming, const juce::String& text);

        /** Whole BPM, in mono digits. */
        void setTempo (double bpm);

        /** Peak levels in dB, left and right, drawn as two 4 px bars. */
        void setMeter (double leftDb, double rightDb);

        /** Lights Live or Replay. */
        void setLive (bool live);

        std::function<void()> onLive, onReplay, onKey;

        juce::String statusText() const   { return status.getText(); }
        bool isStreaming() const          { return streaming; }
        juce::String tempoText() const    { return tempo; }
        float meterFraction (int channel) const  { return meter[(size_t) juce::jlimit (0, 1, channel)]; }
        juce::Button& liveKey()           { return live; }
        juce::Button& replayKey()         { return replay; }
        juce::Button& apiKeyButton()      { return apiKey; }

        /** The status text is a juce::Label (a screen reader reads it); tests listen to it to see every status shown. */
        juce::Label& statusLabel()        { return status; }

        /** Sixteen's lockup (apps/sixteen/brand/sixteen-lockup.svg, mark plus wordmark), drawn as one drawable; null only if the SVG failed to parse. */
        const juce::Drawable* brandLockup() const  { return lockup.get(); }

        /** Where the lockup's content box (not its light ground border) is drawn, in this component's coordinates. */
        juce::Rectangle<float> lockupArea() const;

        void paint (juce::Graphics&) override;
        void resized() override;
        void lookAndFeelChanged() override;

    private:
        juce::Rectangle<int> displayArea() const;

        int ledX() const;

        std::unique_ptr<juce::Drawable> lockup;
        juce::Label status;
        Key live { "Live", font (12.0f, 600), juce::Justification::centred, 12 },
            replay { "Replay", font (12.0f, 600), juce::Justification::centred, 12 },
            apiKey { "Key", font (12.0f, 600), juce::Justification::centred, 12 };
        bool streaming = false;
        juce::String tempo { "92" };
        std::array<float, 2> meter {};

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StatusStrip)
    };
}
