#pragma once

#include <openui_juce/openui_juce.h>

#include <vector>

namespace openui::audio
{
    /** `Spectrum(value)`: one bar per band, low to high, rising from the bottom of a black display in the theme's meter colour.
        `value` is a list of band levels in dB, usually the host's read-only `$spectrum` (64 log bands, 20 Hz to 20 kHz, dsp-spec
        3.6); it only shows them. Registered through the same API a third party would use (R11). */
    void registerSpectrum (render::ComponentRegistry&);

    /** The display. Public so a host or test can ask what it draws. */
    class Spectrum final : public render::RenderedComponent
    {
    public:
        /** The bottom of the scale: a band at or below it draws nothing. The top is 0 dB. */
        static constexpr double floorDb = -72.0;

        /** The bands as last given, in dB (an entry that is not a number reads as `floorDb`); empty when `value` is not a list. */
        const std::vector<double>& bands() const  { return levels; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        std::vector<double> levels;
    };
}
