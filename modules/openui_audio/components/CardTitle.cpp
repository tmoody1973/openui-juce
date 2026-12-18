// Part of the openui_audio unit, after Knob.cpp: it uses that file's `roleFont`.
namespace openui::audio
{
    namespace { constexpr int titleLinePx = 12; }

    juce::Font captionFont (const theme::Tokens& t)  { return roleFont (t.type.tiny); }

    juce::Font CardTitle::font() const  { return captionFont (theme::themeOf (*this)); }

    void CardTitle::update (const render::ComponentProps& p, const render::RenderContext&)
    {
        const auto next = p.props["text"].toString();

        if (next != text)
        {
            text = next;
            invalidatePreferredSize();
            repaint();
        }
    }

    int CardTitle::getPreferredWidth (int maxWidth)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font(), shownText(), 0.0f, 0.0f);
        return std::min (maxWidth, (int) std::ceil (glyphs.getBoundingBox (0, -1, true).getWidth()) + 2);
    }

    int CardTitle::getPreferredHeight (int)  { return titleLinePx; }

    void CardTitle::paint (juce::Graphics& g)
    {
        g.setColour (theme::themeOf (*this).ink);   // the Knob caption's colour
        g.setFont (font());
        g.drawText (shownText(), getLocalBounds(), juce::Justification::centredLeft, true);
    }

    void registerCardTitle (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"text":{"type":"string"}},"required":["text"],"additionalProperties":false})");

        registry.add ({ "CardTitle", schema,
                        "The small tracked-capitals title at the top of a Card (\"Groove\" prints as GROOVE). Use it in place of "
                        "InlineHeader as the first child of a Card.",
                        {},
                        [] { return std::make_unique<CardTitle>(); } });
    }
}
