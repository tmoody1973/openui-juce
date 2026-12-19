namespace openui::audio
{
    namespace
    {
        enum class Kind { number, integer, toggle, choice };

        /** A name the language can write as `$name`: an identifier, not a keyword (lang/Text.h). */
        bool isVariableName (const juce::String& id)
        {
            if (id.isEmpty() || lang::isKeyword (id) || ! lang::isIdentStart ((char32_t) id[0]))
                return false;

            for (auto p = id.getCharPointer(); ! p.isEmpty(); ++p)
                if (! lang::isIdentChar ((char32_t) *p))
                    return false;

            return true;
        }

        /** The store key for a name given with or without one leading `$`. */
        juce::String storeKey (const juce::String& name)
        {
            return "$" + (name.startsWithChar ('$') ? name.substring (1) : name);
        }

        Kind kindOf (juce::RangedAudioParameter& p)
        {
            if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr)    return Kind::toggle;
            if (dynamic_cast<juce::AudioParameterChoice*> (&p) != nullptr)  return Kind::choice;
            if (dynamic_cast<juce::AudioParameterInt*> (&p) != nullptr)     return Kind::integer;
            return Kind::number;
        }

        bool isNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        /** A number, or text that is one whole finite number (an Input writes text, part 0 N1): the JS-trimmed text parses
            entirely, so "12abc", "nan", "inf" and "" are not numbers. Units ("1.2 kHz") are not read. Text with no digit
            is not a number either: stringToNumber reads JS-whitespace-only text (NBSP, U+3000) as 0. */
        std::optional<double> numberIn (const juce::var& v)
        {
            const auto d = isNumber (v) ? (double) v
                         : v.isString() && v.toString().containsAnyOf ("0123456789") ? lang::stringToNumber (v.toString())
                         : std::numeric_limits<double>::quiet_NaN();

            return std::isfinite (d) ? std::optional<double> (d) : std::nullopt;
        }
    }

    /** One bound parameter: its kind, its store key, and the listener that tells the bridge it changed. */
    struct ParameterBridge::Bound final : juce::AudioProcessorParameter::Listener
    {
        Bound (juce::RangedAudioParameter& p, juce::String k, lang::Runtime& r, juce::AsyncUpdater& flushSoon)
            : param (p), key (std::move (k)), kind (kindOf (p)), runtime (r),
              choices (kind == Kind::choice ? static_cast<juce::AudioParameterChoice&> (p).choices : juce::StringArray()),
              soon (flushSoon)
        {
            param.addListener (this);
        }

        ~Bound() override  { param.removeListener (this); }   // under the parameter's listener lock: no call is left in flight

        /** Any thread: a host delivers automation on its audio thread (final review C1). Off the message thread this is one
            atomic store and nothing else; the bridge's timer stores the value. On the message thread, a change the bridge
            did not make (a preset, the host's editor) is flagged too and the batch posted now, so a preset recall of every
            parameter is one evaluation, not one per parameter (final review I1). */
        void parameterValueChanged (int, float) override
        {
            if (! juce::MessageManager::existsAndIsCurrentThread())
            {
                dirty = true;
                return;
            }

            if (writing)
                return;   // the bridge's own write: the writer stores it and tells the controls

            dirty = true;
            soon.triggerAsyncUpdate();
        }

        void parameterGestureChanged (int, bool) override {}

        /** A denormalised parameter value in store units. */
        juce::var toStore (float f) const
        {
            switch (kind)
            {
                case Kind::toggle:   return f >= 0.5f;
                case Kind::choice:   return choices[juce::jlimit (0, choices.size() - 1, juce::roundToInt (f))];
                case Kind::integer:  return juce::roundToInt (f);
                case Kind::number:   break;
            }

            return (double) f;
        }

        juce::var current() const  { return toStore (param.convertFrom0to1 (param.getValue())); }
        float defaultValue() const { return param.convertFrom0to1 (param.getDefaultValue()); }

        /** A store value as a denormalised parameter value, or nothing (reported) when it is of the wrong kind. Out of
            range is not wrong: the parameter clamps it. Not finite is wrong (final review m2): NaN passes jlimit. A
            fraction is wrong for an int parameter: 3.5 is not rounded to a step the person did not ask for. */
        std::optional<float> accept (const juce::var& v) const
        {
            if (kind == Kind::number || kind == Kind::integer)
                if (const auto d = numberIn (v); d && (kind == Kind::number || juce::exactlyEqual (*d, std::round (*d))))
                {
                    const auto& r = param.getNormalisableRange();
                    return (float) juce::jlimit ((double) r.start, (double) r.end, *d);   // in double: 1e39 as float is UB
                }

            if (kind == Kind::toggle && v.isBool())
                return (bool) v ? 1.0f : 0.0f;

            if (kind == Kind::choice && v.isString())
                for (int i = 0; i < choices.size(); ++i)
                    if (choices[i].equalsIgnoreCase (v.toString()))
                        return (float) i;

            lang::Diagnostic d;
            d.source = "host";
            d.code = "runtime-error";
            d.message = key + " takes " + expected() + ", not " + juce::JSON::toString (v, true);
            runtime.reportHostDiagnostic (d);
            return std::nullopt;
        }

        juce::String expected() const
        {
            switch (kind)
            {
                case Kind::toggle:  return "true or false";
                case Kind::choice:  return "one of " + choices.joinIntoString (", ");
                case Kind::integer: return "a whole number";
                case Kind::number:  break;
            }

            return "a number";
        }

        /** Moves the parameter (message thread); false when it already holds the value. `asGesture`: a complete gesture
            of its own, unless a drag on this parameter is open, which the value then joins (final review m1). */
        bool write (float denormalised, bool asGesture)
        {
            const auto normalised = param.convertTo0to1 (denormalised);

            if (juce::approximatelyEqual (param.getValue(), normalised))
                return false;

            const auto own = asGesture && gestures == 0;
            const juce::ScopedValueSetter<bool> mine (writing, true);

            if (own)
                param.beginChangeGesture();

            param.setValueNotifyingHost (normalised);

            if (own)
                param.endChangeGesture();

            return true;
        }

        juce::RangedAudioParameter& param;
        const juce::String key;
        const Kind kind;
        lang::Runtime& runtime;
        const juce::StringArray choices;
        juce::AsyncUpdater& soon;
        std::atomic<bool> dirty { false };   // set on any thread, cleared by ParameterBridge::flush
        bool writing = false;                // message thread: inside the bridge's own setValueNotifyingHost
        int gestures = 0;                    // message thread: connections with a drag open on this parameter
        juce::ListenerList<Connection> links;
    };

    /** One control's link. Its drags open the parameter's gesture (shared with other controls' drags); it is told of
        every change after the store holds it (T5-b). Ends its own open drag when destroyed. */
    class ParameterBridge::Connection final : public render::BindingConnection
    {
    public:
        Connection (ParameterBridge& o, Bound& b, std::function<void (const juce::var&)> changed)
            : owner (o), bound (b), onChanged (std::move (changed))
        {
            bound.links.add (this);
        }

        ~Connection() override
        {
            end();
            bound.links.remove (this);
        }

        void begin() override
        {
            if (! std::exchange (open, true) && bound.gestures++ == 0)
                bound.param.beginChangeGesture();
        }

        void end() override
        {
            if (std::exchange (open, false) && --bound.gestures == 0)
                bound.param.endChangeGesture();
        }

        void move (const juce::var& v) override      { set (v, false); }
        void complete (const juce::var& v) override  { set (v, true); }
        juce::var current() const override            { return bound.current(); }

        void changed (const juce::var& v)
        {
            if (onChanged)
                onChanged (v);
        }

    private:
        void set (const juce::var& v, bool asGesture)
        {
            const auto f = bound.accept (v);

            if (! f || bound.write (*f, asGesture))
                owner.deliver (bound);   // moved; or the wrong kind, and the control goes back to the parameter
        }

        ParameterBridge& owner;
        Bound& bound;
        std::function<void (const juce::var&)> onChanged;
        bool open = false;
    };

    ParameterBridge::ParameterBridge (juce::AudioProcessor& processor, render::Panel& p) : panel (p)
    {
        auto& runtime = panel.runtime();
        juce::AsyncUpdater& soon = *this;   // a private base: converted here, where it is accessible

        for (auto* any : processor.getParameters())
            if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (any))
                if (const auto id = param->getParameterID(); isVariableName (id))
                    bound.emplace ("$" + id, std::make_unique<Bound> (*param, "$" + id, runtime, soon));

        ownNames();

        std::vector<std::pair<juce::String, juce::var>> initial;

        for (const auto& [key, b] : bound)
            initial.emplace_back (key, b->current());

        runtime.setHostStates (std::move (initial));   // applyDefaults skips host-owned names (T4-c)

        runtime.onStateWrite = [this] (const juce::String& name, const juce::var& value, lang::WriteSource source)
        {
            stateWritten (name, value, source);
        };

        panel.setValueBindings (this);
        startTimerHz (60);
    }

    ParameterBridge::~ParameterBridge()
    {
        stopTimer();
        cancelPendingUpdate();
        panel.setValueBindings (nullptr);   // drops every connection, each ending its open drag, before the Bounds go (T5-c)

        auto& runtime = panel.runtime();
        runtime.onStateWrite = nullptr;
        runtime.setHostOwned ({});
    }

    void ParameterBridge::stateWritten (const juce::String& name, const juce::var& value, lang::WriteSource source)
    {
        // host: the bridge's own mirroring, never echoed. control, action and reset move the parameter. A control that is
        // not binding-aware writes only the store, so this is how its value reaches the sound (final review I2); a
        // binding-aware control has already moved the parameter, so write() finds the value equal and does nothing.
        if (source == lang::WriteSource::host)
            return;

        auto* b = find (name);

        if (b == nullptr)
            return;   // not bound; a read-only name keeps the program's value until the next publish

        const auto target = source == lang::WriteSource::reset ? std::optional<float> (b->defaultValue()) : b->accept (value);

        if (target && b->write (*target, true))
            deliver (*b);

        // The store shows the parameter's own value: "saw" becomes "Saw", an out-of-range value its clamp, a wrong kind is undone.
        panel.runtime().setHostState (b->key, b->current());
    }

    void ParameterBridge::deliver (Bound& b)
    {
        const auto v = b.current();
        panel.runtime().setHostState (b.key, v);   // first (queued while the runtime drains, as before), then each control
        b.links.call ([&v] (Connection& c) { c.changed (v); });
    }

    void ParameterBridge::flush()
    {
        // ponytail: every bound parameter's flag is polled (298 in Sixteen), 60 times a second, and automation shows up
        // to one tick late. A lock-free FIFO of changed indices if the poll ever shows in a profile.
        std::vector<std::pair<juce::String, juce::var>> values;
        std::vector<Bound*> moved;

        for (const auto& [key, b] : bound)
            if (b->dirty.exchange (false))
            {
                moved.push_back (b.get());
                values.emplace_back (key, b->current());
            }

        if (moved.empty())
            return;

        panel.runtime().setHostStates (values);   // one evaluation for the lot (final review I1)

        for (size_t i = 0; i < moved.size(); ++i)
        {
            const auto& v = values[i].second;
            moved[i]->links.call ([&v] (Connection& c) { c.changed (v); });
        }
    }

    void ParameterBridge::publish (const juce::String& name, const juce::var& value)
    {
        publish ({ { name, value } });
    }

    void ParameterBridge::publish (const std::vector<std::pair<juce::String, juce::var>>& values)
    {
        auto& runtime = panel.runtime();
        std::vector<std::pair<juce::String, juce::var>> changed;

        for (const auto& [name, value] : values)
        {
            const auto key = storeKey (name);
            jassert (readOnly.contains (key));   // publish is for addReadOnly names only

            if (readOnly.contains (key) && runtime.store().get (key) != value)   // ponytail: compare first, so a meter's frame posts nothing
                changed.emplace_back (key, value);
        }

        if (! changed.empty())
            runtime.setHostStates (std::move (changed));
    }

    void ParameterBridge::addReadOnly (const juce::StringArray& names)
    {
        for (const auto& n : names)
        {
            const auto key = storeKey (n);
            jassert (find (key) == nullptr);   // a parameter's name is already bound, both ways

            if (find (key) == nullptr)
                readOnly.addIfNotAlreadyThere (key);
        }

        ownNames();
    }

    juce::StringArray ParameterBridge::boundNames() const
    {
        juce::StringArray names;

        for (const auto& entry : bound)
            names.add (entry.first);

        return names;
    }

    std::optional<render::BoundValue> ParameterBridge::describe (const juce::String& name) const
    {
        const auto* b = find (name);

        if (b == nullptr)
            return std::nullopt;

        render::BoundValue v;
        v.defaultValue = b->toStore (b->defaultValue());

        if (b->kind == Kind::toggle)
        {
            v.kind = render::BoundValue::Kind::toggle;
        }
        else if (b->kind == Kind::choice)
        {
            v.kind = render::BoundValue::Kind::choice;
            v.choices = b->choices;
        }
        else
        {
            // ponytail: start, end, interval and skew are copied, not a range's custom functions. dsp_core's dB ranges
            // have them, but their mapping is the plain linear one copied here; only their snap window (a restore of
            // the default comes back exactly) is not, which a bound control does not need. Wrap convertFrom0to1 if a
            // non-linear custom mapping ever appears.
            const auto& r = b->param.getNormalisableRange();
            v.kind = render::BoundValue::Kind::number;
            v.range = { r.start, r.end, b->kind == Kind::integer ? 1.0 : (double) r.interval, r.skew, r.symmetricSkew };

            auto* param = &b->param;
            v.unit = param->getLabel();
            v.toText = [param] (double x) { return param->getText (param->convertTo0to1 ((float) x), 0); };
        }

        return v;
    }

    std::unique_ptr<render::BindingConnection> ParameterBridge::connect (const juce::String& name,
                                                                         std::function<void (const juce::var&)> onChanged)
    {
        auto* b = find (name);
        return b == nullptr ? nullptr : std::make_unique<Connection> (*this, *b, std::move (onChanged));
    }

    ParameterBridge::Bound* ParameterBridge::find (const juce::String& name) const
    {
        const auto it = bound.find (storeKey (name));
        return it == bound.end() ? nullptr : it->second.get();
    }

    void ParameterBridge::ownNames()
    {
        auto names = readOnly;

        for (const auto& entry : bound)
            names.add (entry.first);

        panel.runtime().setHostOwned (names);
    }
}
