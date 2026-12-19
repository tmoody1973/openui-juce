// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `numberOf`.
namespace openui::audio
{
    namespace
    {
        constexpr int spectrumHeightPx = 72, spectrumInsetPx = 8;   // the Scope's display: 72 px, 8 px in
    }

    void Spectrum::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        std::vector<double> next;

        if (const auto* list = p.props["value"].getArray())
            for (const auto& band : *list)
                next.push_back (numberOf (band).value_or (floorDb));

        if (next != levels)   // an unchanged spectrum repaints nothing
        {
            levels = std::move (next);
            repaint();
        }
    }

    int Spectrum::getPreferredWidth (int maxWidth)  { return maxWidth; }
    int Spectrum::getPreferredHeight (int)          { return spectrumHeightPx; }

    void Spectrum::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        g.setColour (t.display);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), t.radiusMedium);

        const auto area = getLocalBounds().reduced (spectrumInsetPx).toFloat();

        if (area.isEmpty() || levels.empty())
            return;

        // One bar per band with a 1 px gap where there is room; a band fills from the bottom by its place between floorDb and 0 dB.
        const auto slot = area.getWidth() / (float) levels.size();
        const auto gap = slot >= 3.0f ? 1.0f : 0.0f;
        g.setColour (t.meter);

        for (size_t i = 0; i < levels.size(); ++i)
        {
            const auto h = area.getHeight() * (float) juce::jlimit (0.0, 1.0, (levels[i] - floorDb) / -floorDb);

            if (h > 0.0f)
                g.fillRect (area.getX() + slot * (float) i, area.getBottom() - h, slot - gap, h);
        }
    }

    void registerSpectrum (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"array","items":{"type":"number"}}},"required":["value"],"additionalProperties":false})");

        registry.add ({ "Spectrum", schema,
                        "The output's frequency spectrum as bars, low to high, in a dark display. value is $spectrum, the master output's "
                        "64 band levels in dB (20 Hz to 20 kHz), a read-only value the host keeps; never declare or write it. It takes no "
                        "size: it fills its row. It only shows.",
                        {},
                        [] { return std::make_unique<Spectrum>(); } });
    }
}
