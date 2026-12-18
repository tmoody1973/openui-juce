// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont` and `numberOf`.
namespace openui::audio
{
    namespace
    {
        // A hairline track with a graphite fill under a tiny uppercase label (docs/mockups/light/NOTES.md palette), the same
        // label line a Knob has. A painted component: juce::ProgressBar takes its look from LookAndFeel::drawProgressBar, whose
        // overrides would be the renderer's, and it keeps its own `double&` and a timer that this bar has no use for.
        constexpr int labelHeightPx = 12, labelGapPx = 6, barHeightPx = 6, preferredWidthPx = 240;
        constexpr float barRadiusPx = 2.0f;

        /** "7.6", "13", "26": one decimal at most, no trailing ".0". */
        juce::String shortNumber (double v)
        {
            auto text = juce::String (v, 1);
            return text.endsWith (".0") ? text.dropLastCharacters (2) : text;
        }
    }

    juce::String Progress::valueText() const
    {
        return shortNumber (shownValue) + " of " + shortNumber (shownMax);
    }

    void Progress::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        shownValue = numberOf (p.props["value"]).value_or (0.0);
        shownMax = numberOf (p.props["max"]).value_or (0.0);
        shownFraction = shownMax > 0.0 ? juce::jlimit (0.0, 1.0, shownValue / shownMax) : 0.0;

        const auto newLabel = p.props["label"].toString();

        if (newLabel != label)
        {
            label = newLabel;
            invalidatePreferredSize();
        }

        repaint();
    }

    int Progress::getPreferredWidth (int maxWidth)   { return std::min (maxWidth, preferredWidthPx); }
    int Progress::getPreferredHeight (int)           { return labelHeightPx + labelGapPx + barHeightPx; }

    void Progress::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        auto area = getLocalBounds();
        auto bar = area.removeFromBottom (barHeightPx).toFloat();
        auto text = area.removeFromTop (labelHeightPx);

        g.setFont (roleFont (t.type.value));
        g.setColour (t.muted);
        const auto value = valueText();
        g.drawText (value, text.removeFromRight ((int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), value)) + 2),
                    juce::Justification::centredRight, false);

        g.setFont (roleFont (t.type.tiny));
        g.setColour (t.ink);
        g.drawText (label.toUpperCase(), text, juce::Justification::centredLeft, true);

        g.setColour (t.hairline);
        g.fillRoundedRectangle (bar, barRadiusPx);

        if (shownFraction > 0.0)
        {
            g.setColour (t.key);
            g.fillRoundedRectangle (bar.withWidth (std::max (barRadiusPx * 2.0f, bar.getWidth() * (float) shownFraction)), barRadiusPx);
        }
    }

    void registerProgress (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"number"},"max":{"type":"number"},"label":{"type":"string"}},"required":["value","max"],"additionalProperties":false})");

        registry.add ({ "Progress", schema,
                        "A horizontal bar showing value out of max, with an optional label above it and \"value of max\" beside "
                        "the label. value is any number: a $variable (a read-only counter such as $pads_seconds_left) or a "
                        "computed one. It only shows; nothing a person does changes it.",
                        {},
                        [] { return std::make_unique<Progress>(); } });
    }
}
