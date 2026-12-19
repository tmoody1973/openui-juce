// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont` and `numberOf`.
namespace openui::audio
{
    namespace
    {
        // The Meter's display (docs/mockups/light/4-rack.html, the master meter), taller for one line of readings above the bar.
        constexpr int loudDisplayPx = 40, loudInsetPx = 8, loudTextPx = 14, loudBarPx = 4, loudLabelPx = 12, loudLabelGapPx = 6,
                      loudWidthPx = 300;

        juce::String loudReading (const std::optional<double>& v)  { return v.has_value() ? juce::String (*v, 1) : juce::String ("--"); }
    }

    double LoudnessMeter::fraction() const
    {
        return values[0].has_value() ? juce::jlimit (0.0, 1.0, (*values[0] - floorLufs) / -floorLufs) : 0.0;
    }

    juce::String LoudnessMeter::readoutText() const
    {
        return "M " + loudReading (values[0]) + "  S " + loudReading (values[1]) + "  I " + loudReading (values[2]) + " LUFS  TP "
             + loudReading (values[3]) + " dBTP";
    }

    void LoudnessMeter::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        values = { numberOf (p.props["momentary"]), numberOf (p.props["shortTerm"]), numberOf (p.props["integrated"]), numberOf (p.props["truePeak"]) };
        const auto newLabel = p.props["label"].toString();

        if (newLabel != label)
        {
            label = newLabel;
            invalidatePreferredSize();
        }

        repaint();
    }

    int LoudnessMeter::getPreferredWidth (int maxWidth)  { return std::min (maxWidth, loudWidthPx); }
    int LoudnessMeter::getPreferredHeight (int)          { return loudDisplayPx + (label.isEmpty() ? 0 : loudLabelPx + loudLabelGapPx); }

    void LoudnessMeter::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        auto area = getLocalBounds();

        if (label.isNotEmpty())
        {
            g.setFont (roleFont (t.type.tiny));
            g.setColour (t.ink);
            g.drawText (label.toUpperCase(), area.removeFromTop (loudLabelPx), juce::Justification::centredLeft, true);
            area.removeFromTop (loudLabelGapPx);
        }

        const auto display = area.removeFromTop (loudDisplayPx);
        g.setColour (t.display);
        g.fillRoundedRectangle (display.toFloat(), t.radiusMedium);

        auto inner = display.reduced (loudInsetPx);
        g.setFont (roleFont (t.type.value));
        g.setColour (t.displayInk);
        g.drawFittedText (readoutText(), inner.removeFromTop (loudTextPx), juce::Justification::centredLeft, 1, 0.8f);

        const auto bar = inner.removeFromBottom (loudBarPx);
        g.setColour (t.segOff);
        g.fillRect (bar);
        g.setColour (t.meter);
        g.fillRect (bar.withWidth (juce::roundToInt (bar.getWidth() * fraction())));
    }

    void registerLoudnessMeter (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"momentary":{"type":"number"},"shortTerm":{"type":"number"},"integrated":{"type":"number"},"truePeak":{"type":"number"},"label":{"type":"string"}},"required":["momentary","shortTerm","integrated","truePeak"],"additionalProperties":false})");

        registry.add ({ "LoudnessMeter", schema,
                        "A broadcast loudness meter: a bar of momentary loudness and the momentary, short-term and integrated loudness (LUFS) "
                        "and true peak (dBTP) as text, in a dark display, with an optional label above it. Pass the master output's "
                        "$loudness_momentary, $loudness_shortterm, $loudness_integrated and $true_peak. Those are read-only values the host keeps; "
                        "never declare or write them. It only shows.",
                        {},
                        [] { return std::make_unique<LoudnessMeter>(); } });
    }
}
