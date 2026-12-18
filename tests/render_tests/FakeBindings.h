#pragma once

#include <openui_juce/openui_juce.h>

#include <map>
#include <optional>
#include <vector>

// A ValueBindings for the renderer's tests: it describes the names it is given, records every call a control makes
// ("connect:<name>", "begin", "move:<v>", "end", "complete:<v>", "disconnect:<name>") and lets a test play the host
// by calling push() (the parameter changed elsewhere). No audio code.

namespace openui::formtest
{
    struct FakeBindings final : render::ValueBindings
    {
        std::map<juce::String, render::BoundValue> described;   // keyed exactly as FieldBase::boundVar holds the name
        std::vector<juce::String> log;
        std::map<juce::String, std::function<void (const juce::var&)>> listeners;
        std::map<juce::String, juce::var> values;   // what each name is "now" (BindingConnection::current)
        int liveConnections = 0;

        static juce::String text (const juce::var& v)
        {
            if (v.isString())
                return v.toString();

            if (v.isBool())
                return (bool) v ? "true" : "false";

            return juce::String ((double) v, 3);
        }

        void describeNumber (const juce::String& name, double lo, double hi, double interval)
        {
            render::BoundValue b;
            b.range = juce::NormalisableRange<double> (lo, hi, interval);
            b.defaultValue = lo;
            described[name] = std::move (b);
        }

        void describeChoice (const juce::String& name, const juce::StringArray& choices)
        {
            render::BoundValue b;
            b.kind = render::BoundValue::Kind::choice;
            b.choices = choices;
            b.defaultValue = choices[0];
            described[name] = std::move (b);
        }

        void describeToggle (const juce::String& name)
        {
            render::BoundValue b;
            b.kind = render::BoundValue::Kind::toggle;
            b.defaultValue = false;
            described[name] = std::move (b);
        }

        std::optional<render::BoundValue> describe (const juce::String& name) const override
        {
            const auto it = described.find (name);

            if (it == described.end())
                return std::nullopt;

            return it->second;
        }

        std::unique_ptr<render::BindingConnection> connect (const juce::String& name,
                                                            std::function<void (const juce::var&)> onChanged) override
        {
            log.push_back ("connect:" + name);
            listeners[name] = std::move (onChanged);
            ++liveConnections;
            return std::make_unique<Connection> (*this, name);
        }

        /** The host moved the parameter. */
        void push (const juce::String& name, const juce::var& value)
        {
            if (auto it = listeners.find (name); it != listeners.end() && it->second)
                it->second (value);
        }

        int count (const juce::String& prefix) const
        {
            int n = 0;

            for (const auto& l : log)
                if (l == prefix || l.startsWith (prefix + ":"))
                    ++n;

            return n;
        }

    private:
        struct Connection final : render::BindingConnection
        {
            Connection (FakeBindings& o, juce::String n) : owner (o), name (std::move (n)) {}
            ~Connection() override
            {
                owner.log.push_back ("disconnect:" + name);
                owner.listeners.erase (name);
                --owner.liveConnections;
            }

            void begin() override                       { owner.log.push_back ("begin"); }
            void move (const juce::var& v) override     { owner.log.push_back ("move:" + text (v)); }
            void end() override                         { owner.log.push_back ("end"); }
            void complete (const juce::var& v) override { owner.log.push_back ("complete:" + text (v)); }

            juce::var current() const override
            {
                const auto it = owner.values.find (name);
                return it == owner.values.end() ? juce::var() : it->second;
            }

            FakeBindings& owner;
            juce::String name;
        };
    };
}
