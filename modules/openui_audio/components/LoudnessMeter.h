#pragma once

#include <openui_juce/openui_juce.h>

#include <array>
#include <optional>

namespace openui::audio
{
    /** `LoudnessMeter(momentary, shortTerm, integrated, truePeak, label?)`: a black display with a bar of momentary loudness and the
        four readings as text (dsp-spec 3.6). The values are LUFS and dBTP, usually the host's read-only `$loudness_momentary`,
        `$loudness_shortterm`, `$loudness_integrated` and `$true_peak`; it only shows them. Silence (-inf) or anything that is not a
        number reads as "--". Registered through the same API a third party would use (R11). */
    void registerLoudnessMeter (render::ComponentRegistry&);

    /** The meter. Public so a host or test can ask what it shows. */
    class LoudnessMeter final : public render::RenderedComponent
    {
    public:
        /** The bar's scale: -60 LUFS (empty) to 0 LUFS (full). */
        static constexpr double floorLufs = -60.0;

        /** How much of the bar momentary loudness fills, 0 to 1. */
        double fraction() const;
        /** "M -18.2  S -19.0  I -23.1 LUFS  TP -1.3 dBTP": one decimal, "--" for a missing value. */
        juce::String readoutText() const;
        juce::String labelText() const  { return label; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        std::array<std::optional<double>, 4> values;   // momentary, short-term, integrated, true peak
        juce::String label;
    };
}
