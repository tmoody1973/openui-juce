// Part of the openui_audio unit, after Knob.cpp: it reuses that file's `roleFont` and `numberOf`.
namespace openui::audio
{
    namespace
    {
        constexpr int headerHeightPx = 22, headerGapPx = 8, positionRefreshHz = 4, followsHeightPx = 14, keyWidthPx = 52, keyGapPx = 4;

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

        for (auto* b : std::initializer_list<juce::Button*> { &bypassButton, &changeButton, &upButton, &downButton, &removeButton })
            addChildComponent (b);

        // The header's keys (spec 2.4, S9). The host clamps a move past either end and ignores one for a device it has not placed.
        upButton.onClick = [this] { if (services.move != nullptr && position > 1) services.move (kind, slot, position - 1); timerCallback(); };
        downButton.onClick = [this] { if (services.move != nullptr && position > 0) services.move (kind, slot, position + 1); timerCallback(); };
        removeButton.onClick = [this] { if (services.remove != nullptr) services.remove (kind, slot); timerCallback(); };
        changeButton.onClick = [this] { if (services.prefill != nullptr) services.prefill ("Change the " + displayName() + ": "); };   // decision 024: never sends
        bypassButton.onClick = [this] { if (bypassLink != nullptr) bypassLink->complete (bypassButton.getToggleState()); };   // one gesture on the host
    }

    Device::~Device()
    {
        if (panelServices != nullptr)
            panelServices->bindingClients.remove (this);

        bypassLink.reset();   // while the host's bindings still exist (R11 rule 5)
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

    /** The prefix of the device's parameter IDs: "pads", "synth2", "fx5". */
    juce::String Device::deviceId() const
    {
        return kind == "pads" ? juce::String ("pads") : (kind == "synth" ? "synth" : "fx") + juce::String (slot);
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

        if (ctx.services != panelServices)
        {
            if (panelServices != nullptr)
                panelServices->bindingClients.remove (this);

            panelServices = ctx.services;

            if (panelServices != nullptr)
                panelServices->bindingClients.add (this);
        }

        const auto number = numberOf (p.props["slot"]);
        kind = p.props["kind"].toString();
        slot = number.has_value() && *number == std::floor (*number) ? (int) *number : 0;
        typeName = p.props["type"].toString();
        nameProp = p.props["name"].toString();
        settings = p.props["settings"];
        ready = ! ctx.streaming && ! ctx.statementOpen;   // the arguments may be half written until the reply has ended

        if (ready)
        {
            reconsider();
            relink();
        }

        repaint();
        queueReport();
    }

    /** The Bypass switch follows `{device}_bypass` on the host; with no host value to bind, it is hidden. */
    void Device::relink()
    {
        auto* host = panelServices != nullptr ? panelServices->bindings : nullptr;
        const auto name = key().has_value() ? deviceId() + "_bypass" : juce::String();

        if (host == nullptr || name.isEmpty() || ! host->describe (name).has_value())
        {
            bypassLink.reset();
            linkedName = {};
        }
        else if (bypassLink == nullptr || linkedName != name)
        {
            juce::Component::SafePointer<Device> self (this);
            bypassLink = host->connect (name, [self] (const juce::var& v)
            {
                if (self != nullptr)
                    self->bypassButton.setToggleState ((bool) v, juce::dontSendNotification);   // shown, nothing goes back
            });
            linkedName = bypassLink != nullptr ? name : juce::String();

            if (bypassLink != nullptr)
                bypassButton.setToggleState ((bool) bypassLink->current(), juce::dontSendNotification);
        }

        layoutHeader();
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

        juce::StringArray refusedKeys;   // settings the host could not use, from both calls below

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
                    refusedKeys.addArray (services.applyStartingSettings (kind, slot, settings));

                if (services.setActive != nullptr)
                    services.setActive (kind, slot, true);
            }

            startTimerHz (positionRefreshHz);
        }

        applyType();

        // Spoken edits (position, input, bypass): the host applies them at the first mount and once after each new reply that wrote this Device.
        if (services.applySettingChanges != nullptr && settings.getDynamicObject() != nullptr && (services.removed == nullptr || ! services.removed (kind, slot)))
            refusedKeys.addArray (services.applySettingChanges (kind, slot, settings));

        if (! refusedKeys.isEmpty())
            problem = "Device " + kind + " " + juce::String (slot) + " settings not used (unknown name or wrong kind of value): " + refusedKeys.joinIntoString (", ");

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
        collapsed = false;
        follows = {};
        stopTimer();
        layoutHeader();

        if (services.setActive != nullptr)
            services.setActive (was.kind, was.slot, false);

        for (auto* other : liveDevices()[&services])
            if (other != this && other->key() == was)
            {
                render::afterPass (*other, [other] { if (other->ready) other->reconsider(); });
                break;
            }
    }

    /** Polled while the Device holds its slot: its place, whether its remove key took it off, and what an effect hears (all the
        host's, which may change under it: another device's move, a host preset, a rebuilt routing). */
    void Device::timerCallback()
    {
        const auto shown = services.position != nullptr && key().has_value() ? services.position (kind, slot) : 0;
        const auto off = owning && services.removed != nullptr && services.removed (kind, slot);
        const auto heard = owning && ! off ? sourceText() : juce::String();

        if (shown != position)
        {
            position = shown;
            repaint();
        }

        if (off != collapsed || heard != follows)
        {
            collapsed = off;
            follows = heard;
            invalidatePreferredSize();
            resized();
            repaint();
        }
    }

    /** Decision 024: "Follows " and the effect's source, the source Device's own name when the panel has one; or the engine's
        silence diagnostic. Written from the engine's routing, never from the program. */
    juce::String Device::sourceText() const
    {
        if (kind != "effect" || services.source == nullptr || ! key().has_value())
            return {};

        const auto heard = services.source (slot);

        if (heard.silence.isNotEmpty())
            return heard.silence;

        if (heard.name.isEmpty())
            return {};

        for (auto* other : liveDevices()[&services])
            if (other != this && other->owning && other->kind == heard.kind && other->slot == heard.slot)
                return "Follows " + other->displayName() + (heard.preFilter ? " before its filter" : "");

        return "Follows " + heard.name;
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

    int Device::topHeight() const  { return headerHeightPx + (follows.isNotEmpty() ? followsHeightPx : 0) + headerGapPx; }

    int Device::getPreferredHeight (int width)
    {
        int h = topHeight();

        for (auto& c : body)
            if (c != nullptr && ! collapsed)
                h += dynamic_cast<RenderedComponent*> (c.getComponent()) != nullptr
                         ? static_cast<RenderedComponent*> (c.getComponent())->getPreferredHeight (width)
                         : c->getHeight();

        return h;
    }

    int Device::getPreferredWidth (int maxWidth)  { return maxWidth; }

    /** The keys sit at the header's right end: Bypass, Change, Up, Down, Remove. Only a Device that holds its slot, and is not removed, shows them. */
    void Device::layoutHeader()
    {
        const auto keys = owning && ! collapsed;
        auto row = getLocalBounds().removeFromTop (headerHeightPx).reduced (0, 2);

        for (auto* b : { &removeButton, &downButton, &upButton, &changeButton })
        {
            b->setVisible (keys);
            b->setBounds (row.removeFromRight (keyWidthPx));
            row.removeFromRight (keyGapPx);
        }

        bypassButton.setVisible (keys && bypassLink != nullptr);
        bypassButton.setBounds (row.removeFromRight (keyWidthPx + 12));
    }

    void Device::resized()
    {
        layoutHeader();
        int y = topHeight();

        for (auto& c : body)
            if (c != nullptr)
            {
                c->setVisible (! collapsed);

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

        if (owning && ! collapsed)   // the keys take the right end
            text.setRight (bypassButton.isVisible() ? bypassButton.getX() - keyGapPx : changeButton.getX() - keyGapPx);

        g.setColour (t.ink);
        g.setFont (roleFont (t.type.label));
        const auto number = owning && ! collapsed && position > 0 ? juce::String (position) : juce::String ("-");
        g.drawText (number, text.removeFromLeft (20), juce::Justification::centredLeft, false);
        g.drawText (displayName(), text.removeFromLeft (text.getWidth() / 2), juce::Justification::centredLeft, true);

        g.setColour (t.secondaryInk);
        g.setFont (roleFont (t.type.tiny));
        g.drawText (collapsed ? juce::String ("REMOVED") : kind.toUpperCase(), text, juce::Justification::centredRight, false);

        if (follows.isNotEmpty())
            g.drawText (follows, getLocalBounds().withTrimmedTop (headerHeightPx).removeFromTop (followsHeightPx).withTrimmedLeft (12),
                        juce::Justification::centredLeft, true);
    }

    //==========================================================================
    void registerDevice (render::ComponentRegistry& registry, DeviceServices& services)
    {
        const auto schema = juce::JSON::parse (R"({"type":"object","properties":{"kind":{"type":"string","enum":["pads","synth","effect"]},"slot":{"type":"integer","minimum":1,"maximum":8},"children":{"type":"array","items":{}},"type":{"type":"string","enum":["EQ","Compressor","Delay","Reverb","Chorus","Phaser","Drive","Limiter"]},"name":{"type":"string"},"settings":{"type":"object"}},"required":["kind","slot","children"],"additionalProperties":false})");

        registry.add ({ "Device", schema,
                        "One device of the rack: its slot is switched on while it is on the panel and off when it is removed. "
                        "kind \"pads\" (slot 1), \"synth\" (slot 1 to 3) or \"effect\" (slot 1 to 8, with type the effect: EQ, Compressor, Delay, "
                        "Reverb, Chorus, Phaser, Drive or Limiter). Two Devices never share a slot. It draws the device's header (its place in the chain, name, kind, "
                        "a Bypass switch and Up, Down and Remove keys; an effect's also says what it hears) over its children, one Stack of the device's "
                        "controls. name defaults to the kind and slot, or the effect's type.",
                        { "children" },
                        [&services] { return std::make_unique<Device> (services); } });
    }
}
