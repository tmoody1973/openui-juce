// Part of the openui_audio unit, after Knob.cpp.
namespace openui::audio
{
    namespace
    {
        constexpr int keyboardHeightPx = 96, whiteKeysShown = 14, highestNote = 59;   // docs/mockups/light/3-synth.html: C1 to B2, 96 px
    }

    Keyboard::Keyboard (KeyboardServices& s) : services (s)
    {
        keys.setWantsKeyboardFocus (false);   // a click must not take focus from the window: PadKeys needs it
        keys.clearKeyMappings();              // and no computer key is a note: a, s, d, f, q, w, e, r, z, x, c, v are pad keys
        keys.setScrollButtonsVisible (false);
        keys.setAvailableRange (lowestNote(), highestNote);
        keys.setLowestVisibleKey (lowestNote());
        keys.setOctaveForMiddleC (3);
        keys.setEnabled (false);              // until a known device switches it on
        state.addListener (this);
        addAndMakeVisible (keys);
        setWantsKeyboardFocus (false);
    }

    Keyboard::~Keyboard()
    {
        releaseHeldKeys();   // a held key must not leave its synth voice sounding
        state.removeListener (this);
    }

    void Keyboard::update (const render::ComponentProps& p, const render::RenderContext& ctx)
    {
        if (ctx.statementOpen)   // the name may be half written
            return;

        const auto device = p.props["device"].toString();
        const auto slot = device.startsWith ("synth") ? device.substring (5).getIntValue() : 0;
        const auto next = slot >= 1 && slot <= 3 && device == "synth" + juce::String (slot) ? slot + 1 : 0;

        if (next != channelNumber)
            releaseHeldKeys();   // on the channel they were pressed on, while the listener is still attached

        channelNumber = next;
        keys.setEnabled (channelNumber != 0);

        if (channelNumber != 0)
            keys.setMidiChannel (channelNumber);
    }

    int Keyboard::getPreferredWidth (int maxWidth)  { return maxWidth; }
    int Keyboard::getPreferredHeight (int)          { return keyboardHeightPx; }

    void Keyboard::resized()
    {
        keys.setBounds (getLocalBounds());
        keys.setKeyWidth ((float) getWidth() / (float) whiteKeysShown);
    }

    void Keyboard::lookAndFeelChanged()    { applyColours(); }
    void Keyboard::parentHierarchyChanged()  { applyColours(); }

    // Sixteen's light look (docs/mockups/light/3-synth.png): off-white keys, graphite sharps and separators, the accent for a key held.
    void Keyboard::applyColours()
    {
        const auto& t = theme::themeOf (*this);
        keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, t.field);
        keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, t.ink);
        keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, t.key);
        keys.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, t.accent.withAlpha (0.25f));
        keys.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, t.accent);
        keys.setColour (juce::MidiKeyboardComponent::textLabelColourId, t.secondaryInk);
        keys.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        keys.repaint();
    }

    // Message thread: the keyboard's own mouse handling calls these inside noteOn and noteOff.
    void Keyboard::releaseHeldKeys()
    {
        if (channelNumber != 0)
            state.allNotesOff (channelNumber);   // the listener posts each note-off on the current channel
    }

    void Keyboard::handleNoteOn (juce::MidiKeyboardState*, int, int note, float velocity)
    {
        if (channelNumber != 0 && services.post != nullptr)
            services.post (note, juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f)), channelNumber);
    }

    void Keyboard::handleNoteOff (juce::MidiKeyboardState*, int, int note, float)
    {
        if (channelNumber != 0 && services.post != nullptr)
            services.post (note, 0, channelNumber);
    }

    void registerKeyboard (render::ComponentRegistry& registry, KeyboardServices& services)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"device":{"type":"string"}},"required":["device"],"additionalProperties":false})");

        registry.add ({ "Keyboard", schema,
                        "An on-screen keyboard of two octaves for one synth, across the width of its row. device is \"synth1\", \"synth2\" or \"synth3\": "
                        "the Device it plays. A click plays a note, low on a key louder; it plays only that synth.",
                        {},
                        [&services] { return std::make_unique<Keyboard> (services); } });
    }
}
