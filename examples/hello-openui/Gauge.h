#pragma once

#include <openui_juce/openui_juce.h>

// A component of your own, registered through the same API as the standard ones (docs/custom-components.md).
namespace hello
{
    /** `Gauge(value, max, label?)`: an arc filled `value / max` of the way round, the label and percentage under it. */
    class Gauge final : public openui::render::RenderedComponent
    {
    public:
        /** Runs on the message thread on every re-parse that changes a prop: change what is shown, never rebuild. */
        void update (const openui::render::ComponentProps& p, const openui::render::RenderContext&) override
        {
            const double max = p.props["max"];
            fraction = max > 0.0 ? juce::jlimit (0.0, 1.0, (double) p.props["value"] / max) : 0.0;
            label = p.props["label"].toString();
            repaint();
        }

        int getPreferredHeight (int) override  { return 140; }

        void paint (juce::Graphics& g) override
        {
            const auto& t = openui::theme::themeOf (*this);   // the Panel's theme, read at paint time
            auto area = getLocalBounds().toFloat().reduced (8.0f);
            const auto text = area.removeFromBottom (20.0f);
            const auto r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
            const auto arc = [&] (double to) { juce::Path p; p.addCentredArc (area.getCentreX(), area.getCentreY(), r, r, 0.0f,
                                                                               -2.36f, -2.36f + 4.72f * (float) to, true); return p; };
            g.setColour (t.hairline);
            g.strokePath (arc (1.0), juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.accent);
            g.strokePath (arc (fraction), juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.ink);
            g.drawText (label + "  " + juce::String (juce::roundToInt (fraction * 100.0)) + "%", text, juce::Justification::centred);
        }

        double fraction = 0.0;   // what the arc shows, 0 to 1 (public so a test can read it)
        juce::String label;
    };

    /** Adds `Gauge` to a registry: a name, a JSON schema for its props (their order is the positional order), the text the
        model's system prompt shows for it, no slots, and a factory that returns a fresh component. */
    inline void registerGauge (openui::render::ComponentRegistry& registry)
    {
        registry.add ({ "Gauge",
                        juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"number"},"max":{"type":"number"},)"
                                           R"("label":{"type":"string"}},"required":["value","max"],"additionalProperties":false})"),
                        "An arc showing value out of max, with an optional label and the percentage under it.",
                        {},
                        [] { return std::make_unique<Gauge>(); } });
    }
}
