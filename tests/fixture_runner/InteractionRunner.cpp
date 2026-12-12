#include "InteractionRunner.h"
#include "Compare.h"

#include <map>

namespace openui::fixtures
{
    namespace
    {
        juce::String compactJson (const juce::var& v)
        {
            return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
        }

        /** A detached copy, as the reference's `json()` (JSON.parse (JSON.stringify (v))). */
        juce::var copyJson (const juce::var& v)  { return juce::JSON::parse (compactJson (v)); }

        /** The reference's `tools` record: a `tool` step sets what that tool returns from then on;
            every call is recorded. A tool no step named is not offered (so the runtime reports
            tool-not-found, actions/008). Answers inside `call`, as the reference's async tools do
            by the time its runner settles. */
        struct ScriptedTools final : lang::ToolProvider
        {
            std::map<juce::String, juce::var> results;
            juce::Array<juce::var> calls;   // { tool, args }

            juce::StringArray toolNames() const override
            {
                juce::StringArray names;

                for (const auto& [name, result] : results)
                    names.add (name);

                return names;
            }

            void call (const juce::String& tool, const juce::var& args, std::function<void (lang::ToolResult)> done) override
            {
                auto* record = new juce::DynamicObject();
                record->setProperty ("tool", tool);
                record->setProperty ("args", copyJson (args));
                calls.add (record);

                const auto found = results.find (tool);
                done ({ true, found != results.end() ? copyJson (found->second) : juce::var(), {}, {} });
            }
        };

        /** What the reference's test Input and Button register, by statement id. */
        struct InputControl { juce::String formName, field, boundTo; };
        struct ButtonControl { juce::String formName, label; juce::var action; };

        struct Controls
        {
            std::map<juce::String, InputControl> inputs;
            std::map<juce::String, ButtonControl> buttons;
        };

        /** The reference's handlersOf: Form renders its children under its name, Input and Button
            register, any other component renders all its props. */
        void collectControls (const juce::var& value, const juce::String& formName, Controls& out)
        {
            if (auto* items = value.getArray())
            {
                for (const auto& item : *items)
                    collectControls (item, formName, out);

                return;
            }

            const auto* component = lang::asComponent (value);

            if (component == nullptr)
                return;

            if (component->type == "Form")
            {
                collectControls (value["children"], value["name"].toString(), out);
            }
            else if (component->type == "Input")
            {
                const auto* binding = lang::asBinding (value["value"]);
                out.inputs[component->statementId] = { formName, value["name"].toString(),
                                                       binding != nullptr ? binding->target : juce::String() };
            }
            else if (component->type == "Button")
            {
                out.buttons[component->statementId] = { formName, value["label"].toString(), value["action"] };
            }
            else
            {
                for (const auto& prop : component->getProperties())
                    collectControls (prop.value, formName, out);
            }
        }

        juce::var eventToJson (const lang::HostEvent& e)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("type", e.type);
            object->setProperty ("humanFriendlyMessage", e.humanFriendlyMessage);
            if (e.formName.isNotEmpty())   // "no form" is left out: the README reads an absent formName as null
                object->setProperty ("formName", e.formName);
            object->setProperty ("params", copyJson (e.params));
            object->setProperty ("formState", copyJson (e.formState));
            return object;
        }

        /** Plays one `type` or `click` step. False when nothing rendered for its id. */
        bool playStep (lang::Runtime& rt, const juce::var& step)
        {
            Controls controls;
            collectControls (rt.current().root, {}, controls);   // re-walked before every step

            if (step.hasProperty ("type"))
            {
                const auto found = controls.inputs.find (step["type"][0].toString());

                if (found == controls.inputs.end())
                    return false;

                const auto& input = found->second;
                const auto text = step["type"][1];

                // A bound $variable takes the plain value, a form field its componentType (reference Input).
                if (input.boundTo.isNotEmpty())
                    rt.setState (input.boundTo, text);
                else
                    rt.setFieldValue (input.formName, "input", input.field, text);

                return true;
            }

            const auto found = controls.buttons.find (step["click"].toString());

            if (found == controls.buttons.end())
                return false;

            rt.trigger (found->second.label, found->second.formName, found->second.action);
            return true;
        }

        juce::String stepId (const juce::var& step)
        {
            return step.hasProperty ("type") ? step["type"][0].toString() : step["click"].toString();
        }

        /** Consecutive identical calls count once (README). */
        juce::var collapseRepeats (const juce::Array<juce::var>& calls)
        {
            juce::Array<juce::var> kept;

            for (const auto& c : calls)
                if (kept.isEmpty() || ! compareJson (c, kept.getLast()).pass)
                    kept.add (c);

            return kept;
        }

        void compareOutcome (const juce::var& expected, const juce::Array<juce::var>& events,
                             const lang::Runtime& rt, const ScriptedTools& tools, juce::StringArray& diffs)
        {
            const auto& want = expected["events"];
            bool eventsOk = want.size() == events.size();

            for (int k = 0; eventsOk && k < want.size(); ++k)
                eventsOk = matchesListedKeys (events[k], want[k]);

            if (! eventsOk)
                diffs.add ("events: expected " + compactJson (want) + ", got " + compactJson (events));

            if (auto* state = expected["state"].getDynamicObject())
                for (const auto& prop : state->getProperties())
                    if (const auto got = rt.store().get (prop.name.toString()); ! compareJson (got, prop.value).pass)
                        diffs.add ("state " + prop.name.toString() + ": expected " + compactJson (prop.value) + ", got " + compactJson (got));

            if (expected.hasProperty ("toolCalls"))
                if (const auto calls = collapseRepeats (tools.calls); ! compareJson (calls, expected["toolCalls"]).pass)
                    diffs.add ("toolCalls: expected " + compactJson (expected["toolCalls"]) + ", got " + compactJson (calls));
        }
    }

    juce::StringArray runInteractions (const FixtureCase& c, const lang::Library& library, const lang::FunctionMap& functions)
    {
        const auto& steps = c.replay["interactions"];
        const auto& expected = c.replay["expected"];

        if (! steps.isArray() || expected.getDynamicObject() == nullptr)
            return { "interactions.json missing or invalid" };

        ScriptedTools tools;
        int i = 0;

        // Tool steps before the first user step apply before the program mounts.
        for (; i < steps.size() && steps[i].hasProperty ("tool"); ++i)
            tools.results[steps[i]["tool"].toString()] = steps[i]["result"];

        juce::Array<juce::var> events;
        lang::Runtime rt (library, functions, tools);
        rt.onEvent = [&events] (const lang::HostEvent& e) { events.add (eventToJson (e)); };

        rt.push (c.dir.getChildFile ("input.oui").loadFileAsString());
        rt.end();

        juce::StringArray diffs;

        for (; i < steps.size(); ++i)
        {
            const auto& step = steps[i];

            if (step.hasProperty ("tool"))
            {
                tools.results[step["tool"].toString()] = step["result"];
                continue;
            }

            if (! step.hasProperty ("type") && ! step.hasProperty ("click"))
            {
                diffs.add ("step " + juce::String (i) + ": unknown interaction " + compactJson (step));
                break;
            }

            if (! playStep (rt, step))
            {
                diffs.add ("step " + juce::String (i) + ": nothing rendered for " + stepId (step));
                break;
            }
        }

        compareOutcome (expected, events, rt, tools, diffs);
        return diffs;
    }
}
