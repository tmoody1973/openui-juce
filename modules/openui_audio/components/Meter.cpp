// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont` and `numberOf`.
namespace openui::audio
{
    namespace
    {
        // docs/mockups/light/4-rack.html, the master meter: a 30 px black display, 8 px in, two 4 px bars 4 px apart on the unlit
        // track colour. The label is the tiny uppercase line a Knob and a Progress have, above the display.
        constexpr int meterDisplayPx = 30, meterInsetPx = 8, meterBarPx = 4, meterGapPx = 4, meterLabelPx = 12, meterLabelGapPx = 6,
                      meterWidthPx = 216;

        double fractionOf (double dB, double floorDb)  { return juce::jlimit (0.0, 1.0, (dB - floorDb) / -floorDb); }
    }

    double Meter::fraction (int channel) const  { return fractionOf (levels[(size_t) channel], floorDb); }

    void Meter::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        levels = { numberOf (p.props["left"]).value_or (floorDb), numberOf (p.props["right"]).value_or (floorDb) };
        const auto newLabel = p.props["label"].toString();

        if (newLabel != label)
        {
            label = newLabel;
            invalidatePreferredSize();
        }

        repaint();
    }

    int Meter::getPreferredWidth (int maxWidth)  { return std::min (maxWidth, meterWidthPx); }
    int Meter::getPreferredHeight (int)          { return meterDisplayPx + (label.isEmpty() ? 0 : meterLabelPx + meterLabelGapPx); }

    void Meter::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        auto area = getLocalBounds();

        if (label.isNotEmpty())
        {
            g.setFont (roleFont (t.type.tiny));
            g.setColour (t.ink);
            g.drawText (label.toUpperCase(), area.removeFromTop (meterLabelPx), juce::Justification::centredLeft, true);
            area.removeFromTop (meterLabelGapPx);
        }

        const auto display = area.removeFromTop (meterDisplayPx);
        g.setColour (t.display);
        g.fillRoundedRectangle (display.toFloat(), t.radiusMedium);

        auto bars = display.withSizeKeepingCentre (display.getWidth() - 2 * meterInsetPx, 2 * meterBarPx + meterGapPx);

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto bar = bars.removeFromTop (meterBarPx);
            bars.removeFromTop (meterGapPx);
            g.setColour (t.segOff);
            g.fillRect (bar);
            g.setColour (t.meter);
            g.fillRect (bar.withWidth (juce::roundToInt (bar.getWidth() * fraction (channel))));
        }
    }

    void registerMeter (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"left":{"type":"number"},"right":{"type":"number"},"label":{"type":"string"}},"required":["left","right"],"additionalProperties":false})");

        registry.add ({ "Meter", schema,
                        "A stereo level meter: two bars, left above right, in a dark display, with an optional label above it. left and right "
                        "are levels in dBFS, shown from -60 to 0: the master output's $meter_peak_l and $meter_peak_r (peak), or $meter_rms_l "
                        "and $meter_rms_r (average). Those are read-only values the host keeps; never declare or write them. It only shows.",
                        {},
                        [] { return std::make_unique<Meter>(); } });
    }
}
