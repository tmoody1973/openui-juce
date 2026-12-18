#pragma once

#include <openui_juce/openui_juce.h>

#include <array>
#include <functional>

namespace openui::audio
{
    /** What a Scope needs from the host. Must outlive every Scope. Both members are optional. */
    struct ScopeServices
    {
        /** Fills `dest` with the last `n` mono output samples, oldest first (the host's own copy: the analysis tap's, as drained
            on the message thread). Called on the message thread. A null function leaves the scope flat. */
        std::function<void (float* dest, int n)> copySamples;
    };

    /** `Scope()`: the recent output as a trace on a dark display, in the theme's meter colour (docs/mockups/light/3-synth.png,
        OUTPUT). It only shows. Registered through the same API a third party would use (R11). */
    void registerScope (render::ComponentRegistry&, ScopeServices&);

    /** The scope. Public so a host or test can ask what it draws. Refreshes at 30 Hz on the message thread. */
    class Scope final : public render::RenderedComponent, private juce::Timer
    {
    public:
        static constexpr int numSamples = 512;

        explicit Scope (ScopeServices&);
        ~Scope() override;

        /** Pulls the host's samples now and repaints when they changed (the timer does this 30 times a second). */
        void refresh();

        /** The samples as last pulled, oldest first. */
        const std::array<float, numSamples>& drawn() const  { return samples; }

        void update (const render::ComponentProps&, const render::RenderContext&) override;
        int getPreferredWidth (int maxWidth) override;
        int getPreferredHeight (int width) override;
        void paint (juce::Graphics&) override;

    private:
        void timerCallback() override  { refresh(); }

        ScopeServices& services;
        std::array<float, numSamples> samples {};
    };
}
