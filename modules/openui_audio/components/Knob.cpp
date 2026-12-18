#include <cmath>
#include <optional>

namespace openui::audio
{
    namespace
    {
        // docs/mockups/light/2-pads.html knobSVG(): a 48 px dial, a hairline track and a graphite value arc 270 degrees round
        // starting at 7:30, a graphite cap and a light pointer line; the name and the value sit under it.
        constexpr int dialPx = 48, knobWidthPx = 64, nameGapPx = 6, nameHeightPx = 12, valueHeightPx = 14;
        constexpr float svgStartDeg = 135.0f, sweepDeg = 270.0f;

        /** juce::Slider (rotary) that paints the Sixteen dial, and says when a key step or wheel turn is running (JUCE
            sends those through onDragStart / onDragEnd too, which a bound control must not read as a mouse drag). */
        class Dial final : public juce::Slider
        {
        public:
            Dial()
            {
                setSliderStyle (RotaryHorizontalVerticalDrag);
                setTextBoxStyle (NoTextBox, false, 0, 0);
                setWantsKeyboardFocus (true);   // arrow keys move it
                setRotaryParameters (juce::degreesToRadians (svgStartDeg + 90.0f),
                                     juce::degreesToRadians (svgStartDeg + 90.0f + sweepDeg), true);
            }

            bool inKeyOrWheel = false;

            bool keyPressed (const juce::KeyPress& key) override
            {
                const juce::ScopedValueSetter<bool> flag (inKeyOrWheel, true);
                return juce::Slider::keyPressed (key);
            }

            void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
            {
                const juce::ScopedValueSetter<bool> flag (inKeyOrWheel, true);
                juce::Slider::mouseWheelMove (e, w);
            }

            void paint (juce::Graphics& g) override
            {
                const auto& t = theme::themeOf (*this);
                const auto size = (float) juce::jmin (getWidth(), getHeight());
                const auto c = size * 0.5f, r = c - 3.0f;
                const auto v = (float) valueToProportionOfLength (getValue());
                const auto toJuce = [] (float svgDeg) { return juce::degreesToRadians (svgDeg + 90.0f); };
                const auto endDeg = svgStartDeg + sweepDeg * v;

                const auto arc = [&] (float toDeg, float width, juce::Colour colour)
                {
                    juce::Path p;
                    p.addCentredArc (c, c, r, r, 0.0f, toJuce (svgStartDeg), toJuce (toDeg), true);
                    g.setColour (colour);
                    g.strokePath (p, juce::PathStrokeType (width));
                };

                arc (svgStartDeg + sweepDeg, 2.0f, t.hairline);

                if (v > 0.005f)
                    arc (endDeg, 2.5f, t.key);

                g.setColour (t.key);
                g.fillEllipse (c - (r - 6.0f), c - (r - 6.0f), 2.0f * (r - 6.0f), 2.0f * (r - 6.0f));

                const auto at = [&] (float radius)
                {
                    const auto a = juce::degreesToRadians (endDeg);
                    return juce::Point<float> (c + radius * std::cos (a), c + radius * std::sin (a));
                };

                g.setColour (t.keyInk);
                g.drawLine ({ at (r - 15.0f), at (r - 9.0f) }, 2.0f);

                if (hasKeyboardFocus (false))
                {
                    g.setColour (t.focus);
                    g.drawEllipse (0.5f, 0.5f, size - 1.0f, size - 1.0f, 1.5f);
                }
            }
        };

        juce::Font roleFont (const theme::TypeRole& role)
        {
            auto options = juce::FontOptions (role.mono ? juce::Font::getDefaultMonospacedFontName() : juce::String(),
                                              role.size, role.weight >= 600 ? juce::Font::bold : juce::Font::plain);
            return juce::Font (options).withExtraKerningFactor (role.tracking / role.size);
        }

        std::optional<double> numberOf (const juce::var& v)
        {
            if (! (v.isInt() || v.isInt64() || v.isDouble()))
                return std::nullopt;

            const auto d = (double) v;
            return std::isfinite (d) ? std::optional<double> (d) : std::nullopt;
        }

        class KnobComponent final : public render::RenderedComponent, private render::BindingClient
        {
        public:
            KnobComponent()
            {
                dial.setRange (0.0, 1.0);
                dial.onDragStart = [this]
                {
                    if (dial.inKeyOrWheel)
                        return;   // one complete, from onValueChange

                    dragging = true;

                    if (connection != nullptr)
                        connection->begin();
                };
                dial.onDragEnd = [this]
                {
                    if (dial.inKeyOrWheel)
                        return;

                    dragging = false;

                    if (connection != nullptr)
                        connection->end();
                    else
                        writeUnbound();
                };
                dial.onValueChange = [this]
                {
                    repaint();

                    if (connection == nullptr)
                    {
                        if (! dragging)
                            writeUnbound();
                    }
                    else if (dragging)
                    {
                        connection->move (dial.getValue());
                    }
                    else
                    {
                        connection->complete (dial.getValue());
                    }
                };
                addAndMakeVisible (dial);
            }

            ~KnobComponent() override
            {
                // A slider destroyed mid-drag may send onDragEnd from its own destructor: nothing may be left to call.
                dial.onDragStart = nullptr;
                dial.onDragEnd = nullptr;
                dial.onValueChange = nullptr;

                if (services != nullptr)
                    services->bindingClients.remove (this);

                // `connection` goes with the members, while the host's bindings still exist (R11 rule 5).
            }

            void update (const render::ComponentProps& p, const render::RenderContext& ctx) override
            {
                runtime = ctx.runtime;
                joinServices (ctx.services);
                statementOpen = ctx.statementOpen;
                label = p.props["label"].toString();

                const auto it = p.bindings.find ("value");
                const auto var = it != p.bindings.end() ? it->second : juce::String();

                if (! ctx.statementOpen)   // not under a half-written name
                {
                    boundVar = var;
                    refreshBinding();
                }

                applyRange (p.props);

                const auto incoming = numberOf (p.props["value"]);
                const auto shown = incoming ? *incoming
                                            : bound ? numberOf (bound->defaultValue).value_or (dial.getMinimum()) : dial.getMinimum();

                if (! dragging && ! juce::exactlyEqual (dial.getValue(), shown))
                    dial.setValue (shown, juce::dontSendNotification);

                repaint();
            }

            int getPreferredWidth (int) override   { return knobWidthPx; }
            int getPreferredHeight (int) override  { return dialPx + nameGapPx + nameHeightPx + valueHeightPx; }

            void resized() override
            {
                dial.setBounds ((getWidth() - dialPx) / 2, 0, dialPx, dialPx);
            }

            void paint (juce::Graphics& g) override
            {
                const auto& t = theme::themeOf (*this);
                auto area = getLocalBounds().withTrimmedTop (dialPx + nameGapPx);

                g.setColour (t.ink);
                g.setFont (roleFont (t.type.tiny));
                g.drawText (label.toUpperCase(), area.removeFromTop (nameHeightPx), juce::Justification::centred, true);

                g.setColour (t.muted);
                g.setFont (roleFont (t.type.value));
                g.drawText (dial.getTextFromValue (dial.getValue()), area.removeFromTop (valueHeightPx), juce::Justification::centred, true);
            }

        private:
            void bindingsChanged() override
            {
                if (! statementOpen)
                    refreshBinding();
                else
                    dropConnection();
            }

            void joinServices (render::PanelServices* s)
            {
                if (s == services)
                    return;

                if (services != nullptr)
                    services->bindingClients.remove (this);

                services = s;

                if (services != nullptr)
                    services->bindingClients.add (this);
            }

            /** Makes, keeps or drops the connection so it matches the host's bindings and `boundVar`. */
            void refreshBinding()
            {
                auto* host = services != nullptr ? services->bindings : nullptr;

                if (host != nullptr && boundVar.isNotEmpty())
                {
                    if (connection != nullptr && connectedTo == host && connectedName == boundVar)
                        return;

                    if (auto described = host->describe (boundVar))
                    {
                        dropConnection();
                        juce::Component::SafePointer<KnobComponent> self (this);
                        connection = host->connect (boundVar, [self] (const juce::var& v)
                        {
                            if (self != nullptr && ! self->dragging)
                                if (const auto n = numberOf (v))
                                    self->dial.setValue (*n, juce::dontSendNotification);   // shown, nothing goes back
                        });

                        if (connection != nullptr)
                        {
                            connectedTo = host;
                            connectedName = boundVar;
                            bound = std::move (described);
                            return;
                        }
                    }
                }

                dropConnection();
            }

            void dropConnection()
            {
                if (dragging && connection != nullptr)
                    connection->end();   // a drag open on a connection that is going away is closed on it

                dragging = false;
                connection.reset();
                bound.reset();
                connectedTo = nullptr;
                connectedName = {};
            }

            /** The host's range, text and skew when bound; else the program's min and max (0 to 1 by default). */
            void applyRange (const juce::var& props)
            {
                const auto range = bound ? bound->range
                                         : [&]
                                           {
                                               const auto lo = numberOf (props["min"]).value_or (0.0);
                                               const auto hi = numberOf (props["max"]).value_or (1.0);
                                               return juce::NormalisableRange<double> (lo, hi > lo ? hi : lo + 1.0);
                                           }();

                if (! juce::exactlyEqual (range.start, dial.getMinimum()) || ! juce::exactlyEqual (range.end, dial.getMaximum())
                    || ! juce::exactlyEqual (range.interval, dial.getInterval()) || ! juce::exactlyEqual (range.skew, shownSkew))
                {
                    shownSkew = range.skew;
                    dial.setNormalisableRange (range);
                }

                dial.textFromValueFunction = bound && bound->toText ? bound->toText : std::function<juce::String (double)>();
            }

            /** A person moved an unbound knob: write its `$variable` (never while the statement is half-written). */
            void writeUnbound()
            {
                if (runtime == nullptr || boundVar.isEmpty() || statementOpen)
                    return;

                runtime->setState (boundVar, dial.getValue());
            }

            Dial dial;
            juce::String label, boundVar, connectedName;
            lang::Runtime* runtime = nullptr;
            render::PanelServices* services = nullptr;
            render::ValueBindings* connectedTo = nullptr;
            std::optional<render::BoundValue> bound;
            std::unique_ptr<render::BindingConnection> connection;
            double shownSkew = 1.0;
            bool dragging = false, statementOpen = false;
        };
    }

    void registerKnob (render::ComponentRegistry& registry)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"number"},"label":{"type":"string"},"min":{"type":"number"},"max":{"type":"number"}},"required":["value"],"additionalProperties":false})");

        registry.add ({ "Knob", schema,
                        "A rotary knob with its label under it and its value under that. value is a $variable. When the variable "
                        "is a synth parameter's name (pad3_cutoff, seq_swing) the knob takes its range and unit from the parameter and "
                        "ignores min and max; otherwise it runs from min to max (0 to 1 by default).",
                        {},
                        [] { return std::make_unique<KnobComponent>(); },
                        { "value" } });
    }
}
