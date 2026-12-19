#pragma once

#include <openui_juce/openui_juce.h>

#include <array>

namespace openui::audio
{
    /** `Meter(left, right, label?)`: two level bars in a black display, left above right, in the theme's meter colour
        (docs/mockups/light/4-rack.html, the master meter). `left` and `right` are dBFS numbers, usually the host's read-only
        `$meter_peak_l` / `$meter_peak_r` or `$meter_rms_l` / `$meter_rms_r`; it only shows them. Registered through the same API
        a third party would use (R11). */
    void registerMeter (render::ComponentRegistry&);

    /** The meter. Public so a host or test can ask what it shows. */
    class Meter final : public render::RenderedComponent
    {
    public:
        /** The bottom of the scale: a level at or below it draws nothing. The top is 0 dBFS. */
        static constexpr double floorDb = -60.0;

        /** Channel 0 (left) or 1 (right) as last given, in dB; `floorDb` when the value was not a usable number. */
        double levelDb (int channel) const  { return levels[(size_t) channel]; }
        /** How much of the bar the channel fills, 0 to 1. */
        double fraction (int channel) const;
        juce::String labelText() const  { return label; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        std::array<double, 2> levels { floorDb, floorDb };
        juce::String label;
    };
}
