#include <cmath>
#include <functional>
#include <optional>

namespace openui::audio
{
    namespace
    {
        // docs/mockups/light/2-pads.html knobSVG(): a 48 px dial, a hairline track and a graphite value arc 270 degrees round
        // starting at 7:30, a graphite cap and a light pointer line; the name and the value sit under it.
        // `size` "small" (the sixteen filter knobs, two rows of eight): a 40 px dial in a 44 px column. The caption and readout keep
        // their type roles (already the smallest the theme has); the dial's cap, pointer and track scale with its size.
        constexpr int dialPx = 48, knobWidthPx = 64, smallDialPx = 40, smallKnobWidthPx = 44, nameGapPx = 6, nameHeightPx = 12, valueHeightPx = 14;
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
                const auto k = size / (float) dialPx;   // 1 for the full dial
                const auto c = size * 0.5f, r = c - 3.0f * k;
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
                g.fillEllipse (c - (r - 6.0f * k), c - (r - 6.0f * k), 2.0f * (r - 6.0f * k), 2.0f * (r - 6.0f * k));

                const auto at = [&] (float radius)
                {
                    const auto a = juce::degreesToRadians (endDeg);
                    return juce::Point<float> (c + radius * std::cos (a), c + radius * std::sin (a));
                };

                g.setColour (t.keyInk);
                g.drawLine ({ at (r - 15.0f * k), at (r - 9.0f * k) }, 2.0f);

                if (hasKeyboardFocus (false) || getProperties().contains ("focusRingForTest"))   // a graphite ring outside the track, not JUCE's or the browser's blue; a headless test has no focus to give
                {
                    g.setColour (t.ink);
                    const auto w = t.focusWidth;   // 2 px under the high-contrast theme
                    g.drawEllipse (w * 0.5f, w * 0.5f, size - w, size - w, w);
                }
            }
        };

        juce::Font roleFont (const theme::TypeRole& role)
        {
            auto options = juce::FontOptions (role.mono ? juce::Font::getDefaultMonospacedFontName() : juce::String(),
                                              role.size, role.weight >= 600 ? juce::Font::bold : juce::Font::plain);
            return juce::Font (options).withExtraKerningFactor (role.tracking / role.size);
        }

        /** How a value reads under the knob (mockup: "58%", "4.2 kHz", "0.30", "0 st", "-3 dB"). A parameter's own text that is a plain
            number is rounded by the size of its range (a span of 10 or more shows whole numbers, 1 to 10 one decimal, below 1 two)
            and given its unit, with Hz past 1000 as kHz; any other own text ("1/16") is shown as it is. */
        juce::String readoutOf (double x, double span, const juce::String& unit, const std::function<juce::String (double)>& ownText)
        {
            if (ownText != nullptr)
            {
                const auto own = ownText (x);

                if (! own.containsOnly ("0123456789.-+"))
                    return own;

                x = own.getDoubleValue();   // a plain number in the parameter's own terms (a bipolar effect setting reads -0.95 to 0.95, not 0 to 1)
            }

            const auto kilo = unit == "Hz" && std::llround (std::abs (x)) >= 1000;   // on the rounded value: 999.9 Hz is "1 kHz", not "1000 Hz"
            const auto shown = kilo ? x / 1000.0 : x;
            const auto decimals = kilo ? 1 : span >= 10.0 ? 0 : span >= 1.0 ? 1 : 2;
            auto text = decimals == 0 ? juce::String (std::llround (shown)) : juce::String (shown, decimals);   // String (x, 0) is not "no decimals"

            if (decimals > 0 && kilo && text.endsWith (".0"))
                text = text.dropLastCharacters (2);

            if (text.containsOnly ("-0."))
                text = text.replace ("-", {});   // "-0" is 0

            const auto suffix = kilo ? juce::String ("kHz") : unit;
            return suffix.isEmpty() ? text : suffix == "%" ? text + suffix : text + " " + suffix;
        }

        std::optional<double> numberOf (const juce::var& v)
        {
            if (! (v.isInt() || v.isInt64() || v.isDouble()))
                return std::nullopt;

            const auto d = (double) v;
            return std::isfinite (d) ? std::optional<double> (d) : std::nullopt;
        }

        class KnobComponent final : public render::RenderedComponent, private render::BindingClient, private juce::Timer
        {
        public:
            explicit KnobComponent (KnobServices* ks = nullptr) : knobServices (ks)
            {
                if (knobServices != nullptr && knobServices->unusedReason != nullptr)
                    startTimerHz (idlePollHz);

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

                if (const auto nextSmall = p.props["size"].toString() == "small"; nextSmall != compact)
                {
                    compact = nextSmall;
                    resized();
                    invalidatePreferredSize();
                }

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

                refreshIdle();
                repaint();
            }

            int getPreferredWidth (int) override   { return juce::jmax (compact ? smallKnobWidthPx : knobWidthPx, readoutPx + 2, namePx + 2); }
            bool keepsWidthInRow() const override  { return true; }   // a 48 px dial is a fixed design size
            int getPreferredHeight (int) override  { return dialSize() + nameGapPx + nameHeightPx + valueHeightPx; }

            void resized() override
            {
                dial.setBounds ((getWidth() - dialSize()) / 2, 0, dialSize(), dialSize());
            }

            void paint (juce::Graphics& g) override
            {
                const auto& t = theme::themeOf (*this);
                auto area = getLocalBounds().withTrimmedTop (dialSize() + nameGapPx);

                g.setColour (t.ink);
                g.setFont (captionFont (t));
                g.drawText (label.toUpperCase(), area.removeFromTop (nameHeightPx), juce::Justification::centred, false);

                g.setColour (t.muted);
                g.setFont (roleFont (t.type.value));
                g.drawText (dial.getTextFromValue (dial.getValue()), area.removeFromTop (valueHeightPx), juce::Justification::centred, false);
            }

        private:
            /** Decision 024: a setting the host says does nothing draws dimmed, with the reason as the dial's tooltip; and a readout
                whose text the host changed under it (an effect setting's units follow the slot's type) is redrawn. */
            void refreshIdle()
            {
                const auto reason = knobServices != nullptr && knobServices->unusedReason != nullptr && connection != nullptr
                                        ? knobServices->unusedReason (connectedName.trimCharactersAtStart ("$"))
                                        : juce::String();

                if (reason != dial.getTooltip())
                {
                    dial.setTooltip (reason);
                    dial.setAlpha (reason.isEmpty() ? 1.0f : idleAlpha);
                    repaint();
                }

                if (const auto text = dial.getTextFromValue (dial.getValue()); text != shownReadout)
                {
                    shownReadout = text;
                    repaint();
                }
            }

            void timerCallback() override  { refreshIdle(); }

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

                const auto span = range.end - range.start;
                const auto unit = bound ? bound->unit : juce::String();
                const auto own = bound ? bound->toText : std::function<juce::String (double)>();
                const auto read = [span, unit, own] (double x) { return readoutOf (x, span, unit, own); };
                dial.textFromValueFunction = read;
                reserveReadout (range, read);
            }

            /** Room for the longest the readout (and the name) will ever be, so a changing value never moves or clips anything. */
            void reserveReadout (const juce::NormalisableRange<double>& range, const std::function<juce::String (double)>& read)
            {
                const auto& t = theme::themeOf (*this);
                const auto widest = [] (const juce::Font& font, const juce::StringArray& texts)
                {
                    float w = 0.0f;

                    for (const auto& text : texts)
                    {
                        juce::GlyphArrangement glyphs;
                        glyphs.addLineOfText (font, text, 0.0f, 0.0f);
                        w = juce::jmax (w, glyphs.getBoundingBox (0, -1, true).getWidth());
                    }

                    return (int) std::ceil (w);
                };

                juce::StringArray candidates { read (range.start), read (range.end), read (0.0), read (999.9) };

                for (int i = 1; i < 16; ++i)
                    candidates.add (read (range.convertFrom0to1 ((double) i / 16.0)));

                const auto newReadout = widest (roleFont (t.type.value), candidates);
                const auto newName = widest (roleFont (t.type.tiny), { label.toUpperCase() });

                if (newReadout != readoutPx || newName != namePx)
                {
                    readoutPx = newReadout;
                    namePx = newName;
                    invalidatePreferredSize();
                }
            }

            /** A person moved an unbound knob: write its `$variable` (never while the statement is half-written). */
            void writeUnbound()
            {
                if (runtime == nullptr || boundVar.isEmpty() || statementOpen)
                    return;

                runtime->setState (boundVar, dial.getValue());
            }

            static constexpr int idlePollHz = 4;
            static constexpr float idleAlpha = 0.35f;

            KnobServices* knobServices = nullptr;
            Dial dial;
            juce::String label, boundVar, connectedName, shownReadout;
            lang::Runtime* runtime = nullptr;
            render::PanelServices* services = nullptr;
            render::ValueBindings* connectedTo = nullptr;
            std::optional<render::BoundValue> bound;
            std::unique_ptr<render::BindingConnection> connection;
            double shownSkew = 1.0;
            int readoutPx = 0, namePx = 0;
            bool dragging = false, statementOpen = false, compact = false;

            int dialSize() const  { return compact ? smallDialPx : dialPx; }
        };
    }

    namespace
    {
        void addKnob (render::ComponentRegistry& registry, KnobServices* services)
        {
            const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"value":{"type":"number"},"label":{"type":"string"},"min":{"type":"number"},"max":{"type":"number"},"size":{"type":"string","enum":["small"]}},"required":["value"],"additionalProperties":false})");

            registry.add ({ "Knob", schema,
                            "A rotary knob with its label under it and its value under that. value is a $variable. When the variable "
                            "is a synth parameter's name (pad3_cutoff, seq_swing) the knob takes its range and unit from the parameter and "
                            "ignores min and max; otherwise it runs from min to max (0 to 1 by default). size \"small\" is a compact 40 px dial for a "
                            "dense grid of knobs; it is the fifth argument, so a bound knob writes 0, 1 before it.",
                            {},
                            [services] { return std::make_unique<KnobComponent> (services); },
                            { "value" } });
        }
    }

    void registerKnob (render::ComponentRegistry& registry)                          { addKnob (registry, nullptr); }
    void registerKnob (render::ComponentRegistry& registry, KnobServices& services)  { addKnob (registry, &services); }
}
