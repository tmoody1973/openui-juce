#pragma once

#include "ui/Look.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sixteen::ui
{
    /** The Master card (docs/mockups/light/4-rack, right column, under the signal path): a volume dial bound to `master_volume`,
        the limiter switch bound to `master_limiter`, the L/R output meter in a black display, "N of 12 device slots in use" and
        the hint line. Outside the scrolling panel, so it is always in view. Message thread only. */
    class MasterCard final : public juce::Component
    {
    public:
        explicit MasterCard (juce::AudioProcessorValueTreeState&);
        ~MasterCard() override;

        void setSlotsInUse (int n);
        /** Peak levels in dB, left and right. */
        void setMeter (double leftDb, double rightDb);

        juce::String slotsText() const;
        juce::Slider& volume()          { return dial; }
        juce::ToggleButton& limiter()   { return limiterSwitch; }

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Dial final : juce::Slider
        {
            Dial();
            void paint (juce::Graphics&) override;
        };

        struct Switch final : juce::ToggleButton
        {
            void paintButton (juce::Graphics&, bool, bool) override;
        };

        juce::Rectangle<int> meterArea() const;

        Dial dial;
        Switch limiterSwitch;
        juce::AudioProcessorValueTreeState::SliderAttachment volumeLink;
        juce::AudioProcessorValueTreeState::ButtonAttachment limiterLink;
        int slots = 0;
        std::array<float, 2> meter {};
    };
}
