// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont` and `numberOf`.
namespace openui::audio
{
    namespace
    {
        constexpr int headerHeightPx = 22, headerGapPx = 8, positionRefreshHz = 4;

        std::map<const DeviceServices*, std::vector<Device*>>& liveDevices()
        {
            static std::map<const DeviceServices*, std::vector<Device*>> devices;   // oldest first, message thread only
            return devices;
        }

        int slotsOf (const juce::String& kind)  { return kind == "pads" ? 1 : kind == "synth" ? 3 : kind == "effect" ? 8 : 0; }
    }

    Device::Device (DeviceServices& s) : services (s)
    {
        liveDevices()[&services].push_back (this);
    }

    Device::~Device()
    {
        release();
        auto& mine = liveDevices()[&services];
        mine.erase (std::remove (mine.begin(), mine.end(), this), mine.end());

        if (mine.empty())
            liveDevices().erase (&services);
    }

    juce::String Device::displayName() const
    {
        if (nameProp.isNotEmpty())
            return nameProp;

        if (kind == "pads")
            return "Pads";

        if (kind == "effect" && typeName.isNotEmpty())
            return typeName;

        return juce::String (kind.substring (0, 1).toUpperCase() + kind.substring (1)) + " " + juce::String (slot);
    }

    std::optional<Device::Key> Device::key() const
    {
        if (slot >= 1 && slot <= slotsOf (kind))
            return Key { kind, slot };

        return std::nullopt;
    }

    void Device::update (const render::ComponentProps& p, const render::RenderContext& ctx)
    {
        runtime = ctx.runtime;
        const auto number = numberOf (p.props["slot"]);
        kind = p.props["kind"].toString();
        slot = number.has_value() && *number == std::floor (*number) ? (int) *number : 0;
        typeName = p.props["type"].toString();
        nameProp = p.props["name"].toString();
        settings = p.props["settings"];
        ready = ! ctx.streaming && ! ctx.statementOpen;   // the arguments may be half written until the reply has ended

        if (ready)
            reconsider();

        repaint();
        queueReport();
    }

    /** The one place that acts on the host. Ready, valid and the oldest Device for its slot: switch the slot on (and set an
        effect's type). Anything else holds nothing; a Device that held a slot it no longer names lets it go first. */
    void Device::reconsider()
    {
        if (held.has_value() && held != key())
            release();

        problem = {};
        const auto mine = key();

        if (! mine.has_value())
        {
            problem = kind != "pads" && kind != "synth" && kind != "effect"
                        ? "Device needs a kind of pads, synth or effect; this one was dropped."
                        : "Device " + kind + " needs a slot from 1 to " + juce::String (slotsOf (kind)) + "; this one was dropped.";
            return;
        }

        // Another Device holds the slot when it has switched it on (older or younger), or when an older one is ready for it
        // (first written wins). One that holds nothing, such as a dropped Device, never blocks.
        bool olderSeen = true;

        for (auto* other : liveDevices()[&services])
        {
            if (other == this)
            {
                olderSeen = false;
                continue;
            }

            if (! held.has_value() && (other->held == mine || (olderSeen && other->ready && other->key() == mine)))
            {
                problem = "Device " + kind + " " + juce::String (slot) + " is written twice; only the first is used.";
                return;
            }
        }

        const auto applyType = [this]
        {
            if (kind == "effect" && typeName.isNotEmpty() && typeName != appliedType && services.setEffectType != nullptr)
            {
                appliedType = typeName;

                if (! services.setEffectType (slot, typeName))
                    problem = "Effect type " + typeName + " is not one Sixteen has; the effect keeps its type.";
            }
        };

        if (! held.has_value())
        {
            held = mine;
            owning = true;
            appliedType = {};

            // Decision 023: an effect's type first, since a new type writes its defaults; the starting values go over them.
            applyType();

            if (services.removed == nullptr || ! services.removed (kind, slot))
            {
                // The starting values go in before the slot is switched on, and only the host knows whether this is its first placement.
                if (services.applyStartingSettings != nullptr && settings.getDynamicObject() != nullptr)
                    if (const auto refused = services.applyStartingSettings (kind, slot, settings); ! refused.isEmpty())
                        problem = "Device " + kind + " " + juce::String (slot) + " settings not used (unknown name or wrong kind of value): " + refused.joinIntoString (", ");

                if (services.setActive != nullptr)
                    services.setActive (kind, slot, true);
            }

            startTimerHz (positionRefreshHz);
        }

        applyType();

        timerCallback();
    }

    /** Switches the held slot off; the next Device written for that slot, if any, takes it over once this pass is done. */
    void Device::release()
    {
        if (! held.has_value())
            return;

        const auto was = *held;
        held.reset();
        owning = false;
        stopTimer();

        if (services.setActive != nullptr)
            services.setActive (was.kind, was.slot, false);

        for (auto* other : liveDevices()[&services])
            if (other != this && other->key() == was)
            {
                render::afterPass (*other, [other] { if (other->ready) other->reconsider(); });
                break;
            }
    }

    void Device::timerCallback()
    {
        const auto shown = services.position != nullptr && key().has_value() ? services.position (kind, slot) : 0;

        if (shown != position)
        {
            position = shown;
            repaint();
        }
    }

    /** Problems are reported once each, after the first pass that is not streaming. */
    void Device::queueReport()
    {
        if (ready && runtime != nullptr)
            render::afterPass (*this, [this] { reportNew(); });
    }

    void Device::reportNew()
    {
        const auto current = problem.isNotEmpty() ? juce::StringArray { problem } : juce::StringArray();

        for (auto& message : current)
            if (! reported.contains (message) && runtime != nullptr)
            {
                lang::Diagnostic d;
                d.source = "host";
                d.code = "runtime-error";
                d.component = "Device";
                d.message = message;
                runtime->reportHostDiagnostic (d);
            }

        reported = current;
    }

    void Device::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, body, children);
        resized();
    }

    int Device::getPreferredHeight (int width)
    {
        int h = headerHeightPx + headerGapPx;

        for (auto& c : body)
            if (c != nullptr)
                h += dynamic_cast<RenderedComponent*> (c.getComponent()) != nullptr
                         ? static_cast<RenderedComponent*> (c.getComponent())->getPreferredHeight (width)
                         : c->getHeight();

        return h;
    }

    int Device::getPreferredWidth (int maxWidth)  { return maxWidth; }

    void Device::resized()
    {
        int y = headerHeightPx + headerGapPx;

        for (auto& c : body)
            if (c != nullptr)
            {
                const auto h = dynamic_cast<RenderedComponent*> (c.getComponent()) != nullptr
                                   ? static_cast<RenderedComponent*> (c.getComponent())->getPreferredHeight (getWidth())
                                   : c->getHeight();
                c->setBounds (0, y, getWidth(), h);
                y += h;
            }
    }

    void Device::paint (juce::Graphics& g)
    {
        const auto& t = theme::themeOf (*this);
        auto header = getLocalBounds().removeFromTop (headerHeightPx);
        const auto tone = kind == "pads" ? t.devicePads : kind == "synth" ? t.deviceSynth : t.deviceEffect;

        g.setColour (tone);
        g.fillRoundedRectangle (header.removeFromLeft (4).toFloat(), t.radiusSmall);
        auto text = header.withTrimmedLeft (8);

        g.setColour (t.ink);
        g.setFont (roleFont (t.type.label));
        const auto number = owning && position > 0 ? juce::String (position) : juce::String ("-");
        g.drawText (number, text.removeFromLeft (20), juce::Justification::centredLeft, false);
        g.drawText (displayName(), text.removeFromLeft (text.getWidth() / 2), juce::Justification::centredLeft, true);

        g.setColour (t.secondaryInk);
        g.setFont (roleFont (t.type.tiny));
        g.drawText (kind.toUpperCase(), text, juce::Justification::centredRight, false);
    }

    //==========================================================================
    void registerDevice (render::ComponentRegistry& registry, DeviceServices& services)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"kind":{"type":"string","enum":["pads","synth","effect"]},"slot":{"type":"integer","minimum":1,"maximum":8},"children":{"type":"array","items":{}},"type":{"type":"string","enum":["EQ","Compressor","Delay","Reverb","Chorus","Phaser","Drive","Limiter"]},"name":{"type":"string"},"settings":{"type":"object"}},"required":["kind","slot","children"],"additionalProperties":false})");

        registry.add ({ "Device", schema,
                        "One device of the rack: its slot is switched on while it is on the panel and off when it is removed. "
                        "kind \"pads\" (slot 1), \"synth\" (slot 1 to 3) or \"effect\" (slot 1 to 8, with type the effect: EQ, Compressor, Delay, "
                        "Reverb, Chorus, Phaser, Drive or Limiter). Two Devices never share a slot. It draws the device's header (its place in the chain, name and kind) "
                        "over its children, one Stack of the device's controls. name defaults to the kind and slot, or the effect's type.",
                        { "children" },
                        [&services] { return std::make_unique<Device> (services); } });
    }
}
