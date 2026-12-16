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
    }

    /** One bound parameter: its kind, its store key, and the attachment that mirrors it into the store. */
    struct ParameterBridge::Bound
    {
        Bound (juce::RangedAudioParameter& p, juce::String k, lang::Runtime& r)
            : param (p), key (std::move (k)), kind (kindOf (p)), runtime (r),
              choices (kind == Kind::choice ? static_cast<juce::AudioParameterChoice&> (p).choices : juce::StringArray()),
              mirror (p, [this] (float f) { runtime.setHostState (key, toStore (f)); })
        {}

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
            range is not wrong: the parameter clamps it. */
        std::optional<float> accept (const juce::var& v) const
        {
            if ((kind == Kind::number || kind == Kind::integer) && isNumber (v))
                return (float) (double) v;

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
                case Kind::integer:
                case Kind::number:  break;
            }

            return "a number";
        }

        juce::RangedAudioParameter& param;
        const juce::String key;
        const Kind kind;
        lang::Runtime& runtime;
        const juce::StringArray choices;
        juce::ParameterAttachment mirror;   // last: its callback reads the members above
    };

    /** One control's link. Its own attachment tells the control of every change, after storing it: JUCE calls a
        parameter's listeners newest first, so this one runs before the bridge's mirror and must not count on it (T5-b). */
    class ParameterBridge::Connection final : public render::BindingConnection
    {
    public:
        Connection (Bound& b, std::function<void (const juce::var&)> changed)
            : bound (b), onChanged (std::move (changed)),
              attachment (b.param, [this] (float f) { show (bound.toStore (f)); })
        {}

        void begin() override  { attachment.beginGesture(); }
        void end() override    { attachment.endGesture(); }

        void move (const juce::var& v) override
        {
            if (const auto f = bound.accept (v))
                attachment.setValueAsPartOfGesture (*f);
            else
                show (bound.current());   // the control goes back to the parameter
        }

        void complete (const juce::var& v) override
        {
            if (const auto f = bound.accept (v))
                attachment.setValueAsCompleteGesture (*f);
            else
                show (bound.current());
        }

        juce::var current() const override  { return bound.current(); }

    private:
        void show (const juce::var& v)
        {
            bound.runtime.setHostState (bound.key, v);

            if (onChanged)
                onChanged (v);
        }

        Bound& bound;
        std::function<void (const juce::var&)> onChanged;
        juce::ParameterAttachment attachment;   // last: its callback uses the members above
    };

    ParameterBridge::ParameterBridge (juce::AudioProcessor& processor, render::Panel& p) : panel (p)
    {
        auto& runtime = panel.runtime();

        for (auto* any : processor.getParameters())
            if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (any))
                if (const auto id = param->getParameterID(); isVariableName (id))
                    bound.emplace ("$" + id, std::make_unique<Bound> (*param, "$" + id, runtime));

        ownNames();

        for (const auto& [key, b] : bound)
            runtime.setHostState (key, b->current());   // applyDefaults skips host-owned names (T4-c)

        runtime.onStateWrite = [this] (const juce::String& name, const juce::var& value, lang::WriteSource source)
        {
            stateWritten (name, value, source);
        };

        panel.setValueBindings (this);
    }

    ParameterBridge::~ParameterBridge()
    {
        panel.setValueBindings (nullptr);   // drops every connection before the attachments they hold go (T5-c)

        auto& runtime = panel.runtime();
        runtime.onStateWrite = nullptr;
        runtime.setHostOwned ({});
    }

    void ParameterBridge::stateWritten (const juce::String& name, const juce::var& value, lang::WriteSource source)
    {
        // control: the connection already moved the parameter. host: the bridge's own mirroring, never echoed.
        if (source != lang::WriteSource::action && source != lang::WriteSource::reset)
            return;

        auto* b = find (name);

        if (b == nullptr)
            return;   // not bound; a read-only name keeps the program's value until the next publish

        const auto target = source == lang::WriteSource::reset ? std::optional<float> (b->defaultValue()) : b->accept (value);

        if (target)
            b->mirror.setValueAsCompleteGesture (*target);

        // The store shows the parameter's own value: "saw" becomes "Saw", an out-of-range value its clamp, a wrong kind is undone.
        panel.runtime().setHostState (b->key, b->current());
    }

    void ParameterBridge::publish (const juce::String& name, const juce::var& value)
    {
        const auto key = storeKey (name);
        jassert (readOnly.contains (key));   // publish is for addReadOnly names only

        auto& runtime = panel.runtime();

        if (readOnly.contains (key) && runtime.store().get (key) != value)   // ponytail: compare first, so a meter's frame posts nothing
            runtime.setHostState (key, value);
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
            // ponytail: start, end, interval and skew are copied; a range made with custom mapping functions would lose
            // them (none here: dsp_core and AudioParameterFloat use skew). Wrap convertFrom0to1 if one ever appears.
            const auto& r = b->param.getNormalisableRange();
            v.kind = render::BoundValue::Kind::number;
            v.range = { r.start, r.end, b->kind == Kind::integer ? 1.0 : (double) r.interval, r.skew, r.symmetricSkew };

            auto* param = &b->param;
            v.toText = [param] (double x) { return param->getText (param->convertTo0to1 ((float) x), 0); };
        }

        return v;
    }

    std::unique_ptr<render::BindingConnection> ParameterBridge::connect (const juce::String& name,
                                                                         std::function<void (const juce::var&)> onChanged)
    {
        auto* b = find (name);
        return b == nullptr ? nullptr : std::make_unique<Connection> (*b, std::move (onChanged));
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
