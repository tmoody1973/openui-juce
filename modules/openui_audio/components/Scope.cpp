// Part of the openui_audio unit, after Knob.cpp.
namespace openui::audio
{
    namespace
    {
        constexpr int scopeHeightPx = 72, scopeInsetPx = 8, scopeRefreshHz = 30;   // docs/mockups/light/3-synth.html: a 70 px display, 8 px in
    }

    Scope::Scope (ScopeServices& s) : services (s)
    {
        startTimerHz (scopeRefreshHz);
    }

    Scope::~Scope()
    {
        stopTimer();
    }

    void Scope::refresh()
    {
        if (services.copySamples == nullptr)
            return;

        std::array<float, numSamples> next {};
        services.copySamples (next.data(), numSamples);

        if (next != samples)   // silence repaints nothing
        {
            samples = next;
            repaint();
        }
    }

    void Scope::update (const render::ComponentProps&, const render::RenderContext&) {}

    int Scope::getPreferredWidth (int maxWidth)  { return maxWidth; }
    int Scope::getPreferredHeight (int)          { return scopeHeightPx; }

    void Scope::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        g.setColour (t.display);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), t.radiusMedium);

        const auto area = getLocalBounds().reduced (scopeInsetPx).toFloat();

        if (area.isEmpty())
            return;

        juce::Path trace;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto x = area.getX() + area.getWidth() * (float) i / (float) (numSamples - 1);
            const auto y = area.getCentreY() - juce::jlimit (-1.0f, 1.0f, samples[(size_t) i]) * area.getHeight() * 0.5f;

            if (i == 0)
                trace.startNewSubPath (x, y);
            else
                trace.lineTo (x, y);
        }

        g.setColour (t.meter);
        g.strokePath (trace, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
    }

    void registerScope (render::ComponentRegistry& registry, ScopeServices& services)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{},"additionalProperties":false})");

        registry.add ({ "Scope", schema,
                        "The recent output of the instrument as a trace on a dark display. It takes no arguments, shows the whole output and only shows.",
                        {},
                        [&services] { return std::make_unique<Scope> (services); } });
    }
}
