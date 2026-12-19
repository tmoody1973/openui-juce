#include "SixteenTools.h"
#include "PadKeys.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <variant>

namespace sixteen
{
    namespace
    {
        openui::lang::ToolResult toolError (const juce::String& message)
        {
            openui::lang::ToolResult r;
            r.ok = false;
            r.code = "tool-error";
            r.message = message;
            return r;
        }

        /** A whole number from `lo` to `hi`; nothing for any other value (text, a fraction, a bool, NaN). */
        std::optional<int> wholeIn (const juce::var& v, int lo, int hi)
        {
            if (! (v.isInt() || v.isInt64() || v.isDouble()))
                return std::nullopt;

            const auto d = (double) v;

            if (d != std::floor (d) || d < lo || d > hi)
                return std::nullopt;

            return (int) d;
        }

        /** The input schemas say `additionalProperties: false`: an argument the tool does not take is an error. */
        juce::String unexpected (const juce::String& tool, const juce::var& args, const juce::StringArray& takes)
        {
            if (args.isVoid() || args.isUndefined())
                return {};

            const auto* object = args.getDynamicObject();

            if (object == nullptr)
                return tool + " takes an object of arguments.";

            for (const auto& p : object->getProperties())
                if (! takes.contains (p.name.toString()))
                    return tool + " takes no argument named " + p.name.toString() + ".";

            return {};
        }

        /** A refusal of `load_sample`: the plain message, and the two numbers in the data too (`remaining` is max (0, 26 - used)). */
        openui::lang::ToolResult sampleRefusal (const juce::String& message, double needed, double remaining)
        {
            auto r = toolError (message);
            auto* data = new juce::DynamicObject();
            data->setProperty ("neededSeconds", needed);
            data->setProperty ("remainingSeconds", remaining);
            r.data = juce::var (data);
            return r;
        }

        double roundedSeconds (double s)  { return std::round (s * 100.0) / 100.0; }
        juce::var roundedSeconds (const juce::var& s)  { return s.isVoid() ? s : juce::var (roundedSeconds ((double) s)); }
        juce::String seconds (double s)  { return juce::String (s, 1) + " s"; }

        juce::var object (std::initializer_list<std::pair<const char*, juce::var>> properties)
        {
            auto* o = new juce::DynamicObject();

            for (const auto& [name, value] : properties)
                o->setProperty (name, value);

            return juce::var (o);
        }
    }

    SixteenTools::SixteenTools (std::function<bool (int, int)> p, juce::var kitManifest, SetPattern s, SampleHost h, RackHost r, LoudnessHost l)
        : post (std::move (p)), manifest (std::move (kitManifest)), setPattern (std::move (s)), sampleHost (std::move (h)), rackHost (std::move (r)),
          loudnessHost (std::move (l)) {}

    juce::StringArray SixteenTools::toolNames() const  { return { "list_samples", "trigger_pad", "set_pattern", "load_sample", "audition_sample",
                                                                         "list_modules", "list_parameters", "list_devices", "add_device", "set_effect",
                                                                         "move_device", "remove_device", "capture_loudness" }; }

    void SixteenTools::call (const juce::String& tool, const juce::var& args, std::function<void (openui::lang::ToolResult)> done)
    {
        if (tool == "list_samples")
            done (listSamples (args));
        else if (tool == "trigger_pad")
            done (triggerPad (args));
        else if (tool == "set_pattern")
            done (setPatternTool (args));
        else if (tool == "load_sample")
            loadSampleTool (args, std::move (done));
        else if (tool == "audition_sample")
            auditionTool (args, std::move (done));
        else if (tool == "list_modules")
            done (listModules (args));
        else if (tool == "list_devices")
            done (listDevices (args));
        else if (tool == "list_parameters")
            done (listParameters (args));
        else if (tool == "add_device")
            done (addDevice (args));
        else if (tool == "set_effect")
            done (setEffect (args));
        else if (tool == "move_device")
            done (moveDevice (args));
        else if (tool == "remove_device")
            done (removeDevice (args));
        else if (tool == "capture_loudness")
            done (captureLoudness (args));
        else
            done (toolError ("Sixteen has no tool named " + tool + "."));
    }

    openui::lang::ToolResult SixteenTools::listSamples (const juce::var& args) const
    {
        if (const auto why = unexpected ("list_samples", args, {}); why.isNotEmpty())
            return toolError (why);

        juce::Array<juce::var> list;

        if (const auto* files = manifest["files"].getArray())
            for (const auto& f : *files)   // JSON null reads as void, and stays null in the answer
                list.add (object ({ { "name", f["name"] }, { "seconds", f["seconds"].isVoid() ? f["seconds"] : roundedSeconds (f["seconds"]) }, { "tempo", f["tempo"] }, { "key", f["key"] } }));

        openui::lang::ToolResult r;
        r.data = list;
        return r;
    }

    openui::lang::ToolResult SixteenTools::triggerPad (const juce::var& args) const
    {
        if (const auto why = unexpected ("trigger_pad", args, { "pad", "velocity" }); why.isNotEmpty())
            return toolError (why);

        const auto pad = wholeIn (args["pad"], 1, 16);

        if (! pad)
            return toolError ("trigger_pad needs pad, a whole number from 1 to 16.");

        const auto velocityArg = args["velocity"];
        const auto velocity = velocityArg.isVoid() ? std::optional<int> (100) : wholeIn (velocityArg, 1, 127);

        if (! velocity)
            return toolError ("trigger_pad velocity is a whole number from 1 to 127.");

        const auto note = noteForPad (*pad);

        if (post == nullptr || ! post (note, *velocity))
            return toolError ("Pad " + juce::String (*pad) + " could not play: the note queue is full.");

        post (note, 0);   // ponytail: result ignored; pad voices are one-shot, so a dropped note-off is harmless. Check it if pads get gated voices.

        openui::lang::ToolResult r;
        r.data = object ({ { "pad", *pad }, { "velocity", *velocity } });
        return r;
    }

    openui::lang::ToolResult SixteenTools::setPatternTool (const juce::var& args) const
    {
        if (const auto why = unexpected ("set_pattern", args, { "pad", "steps" }); why.isNotEmpty())
            return toolError (why);

        const auto pad = wholeIn (args["pad"], 1, 16);

        if (! pad)
            return toolError ("set_pattern needs pad, a whole number from 1 to 16.");

        const auto* list = args["steps"].getArray();

        if (list == nullptr || list->size() != 16)
            return toolError ("set_pattern needs steps, a list of exactly 16 values.");

        std::array<int, 16> velocities {};
        int on = 0;

        for (int i = 0; i < 16; ++i)
        {
            const auto& step = (*list)[i];
            const auto v = step.isBool() ? std::optional<int> ((bool) step ? 100 : 0) : wholeIn (step, 0, 127);

            if (! v)
                return toolError ("set_pattern steps are whole numbers from 0 (off) to 127, or true and false.");

            velocities[(size_t) i] = *v;
            on += *v > 0 ? 1 : 0;
        }

        if (setPattern == nullptr || ! setPattern (*pad, velocities))
            return toolError ("Pad " + juce::String (*pad) + " could not take a pattern.");

        openui::lang::ToolResult r;
        r.data = object ({ { "pad", *pad }, { "steps", on } });
        return r;
    }

    void SixteenTools::loadSampleTool (const juce::var& args, std::function<void (openui::lang::ToolResult)> done) const
    {
        const auto left = [this] { return sampleHost.secondsLeft ? juce::jmax (0.0, sampleHost.secondsLeft()) : 0.0; };

        if (const auto why = unexpected ("load_sample", args, { "pad", "name" }); why.isNotEmpty())
            return done (sampleRefusal (why, 0.0, left()));

        const auto pad = wholeIn (args["pad"], 1, 16);

        if (! pad)
            return done (sampleRefusal ("load_sample needs pad, a whole number from 1 to 16.", 0.0, left()));

        const auto name = args["name"].toString();
        bool known = false;

        if (const auto* files = manifest["files"].getArray())
            for (const auto& f : *files)
                known = known || (args["name"].isString() && f["name"].toString() == name);

        if (! known)
            return done (sampleRefusal ("load_sample needs name, a sample from list_samples.", 0.0, left()));

        if (! sampleHost.load)
            return done (sampleRefusal ("This host cannot load samples.", 0.0, left()));

        sampleHost.load (*pad, name, [answerTo = std::move (done), name, padNumber = *pad] (SampleLoad r)
        {
            if (! r.ok)
            {
                const auto message = r.reason == "over the 26 s limit"
                                       ? "Loading " + name + " needs " + seconds (r.neededSeconds) + " but only " + seconds (r.remainingSeconds) + " of the 26 s limit are left."
                                       : "Could not load " + name + ": " + r.reason + ".";
                return answerTo (sampleRefusal (message, r.neededSeconds, r.remainingSeconds));
            }

            openui::lang::ToolResult answer;
            answer.data = object ({ { "pad", padNumber }, { "name", name }, { "seconds", roundedSeconds (r.seconds) } });
            answerTo (std::move (answer));
        });
    }

    void SixteenTools::auditionTool (const juce::var& args, std::function<void (openui::lang::ToolResult)> done)
    {
        if (const auto why = unexpected ("audition_sample", args, { "name" }); why.isNotEmpty())
            return done (toolError (why));

        const auto* given = args.getDynamicObject();

        if (given == nullptr || ! given->hasProperty ("name"))
            return done (toolError ("audition_sample needs name, a sample from list_samples, or null to stop."));

        const auto stop = [this, &done]
        {
            ++audition->generation;
            audition->name = {};

            if (sampleHost.stopAudition)
                sampleHost.stopAudition();

            openui::lang::ToolResult r;
            r.data = object ({ { "stopped", true } });
            done (std::move (r));
        };

        if (args["name"].isVoid())   // JSON null
            return stop();

        if (! args["name"].isString())
            return done (toolError ("audition_sample name is a sample from list_samples, or null to stop."));

        const auto name = args["name"].toString();
        bool known = false;

        if (const auto* files = manifest["files"].getArray())
            for (const auto& f : *files)
                known = known || f["name"].toString() == name;

        if (! known)
            return done (toolError ("audition_sample needs name, a sample from list_samples."));

        if (! sampleHost.audition)
            return done (toolError ("This host cannot audition samples."));

        // The same name stops it while it still sounds; once it has ended on its own, clicking it again plays it again.
        if (name == audition->name && juce::Time::getMillisecondCounterHiRes() < audition->endsAtMs)
            return stop();

        const auto generation = ++audition->generation;
        audition->name = name;
        audition->endsAtMs = std::numeric_limits<double>::infinity();

        sampleHost.audition (name, [state = audition, name, generation, answerTo = std::move (done)] (SampleAudition r)
        {
            if (state->generation != generation)   // a stop or a newer audition came first: this one never sounded
            {
                openui::lang::ToolResult superseded;
                superseded.data = object ({ { "stopped", true } });
                return answerTo (std::move (superseded));
            }

            if (! r.ok)
            {
                state->name = {};
                return answerTo (toolError ("Could not audition " + name + ": " + r.reason + "."));
            }

            state->endsAtMs = juce::Time::getMillisecondCounterHiRes() + r.seconds * 1000.0;
            openui::lang::ToolResult answer;
            answer.data = object ({ { "name", name }, { "seconds", roundedSeconds (r.seconds) } });
            answerTo (std::move (answer));
        });
    }

    //==========================================================================
    namespace
    {
        juce::var orNull (const juce::String& s)  { return s.isEmpty() ? juce::var() : juce::var (s); }

        openui::lang::ToolResult answered (juce::var data)
        {
            openui::lang::ToolResult r;
            r.data = std::move (data);
            return r;
        }
    }

    openui::lang::ToolResult SixteenTools::listModules (const juce::var& args) const
    {
        if (const auto why = unexpected ("list_modules", args, {}); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices)
            return toolError ("This host has no rack.");

        juce::Array<juce::var> list;

        for (const auto& d : rackHost.devices())
            list.add (object ({ { "device", d.device }, { "kind", d.kind }, { "active", d.active }, { "type", orNull (d.type) } }));

        list.add (object ({ { "device", "master" }, { "kind", "master" }, { "active", true }, { "type", juce::var() } }));
        return answered (list);
    }

    openui::lang::ToolResult SixteenTools::listDevices (const juce::var& args) const
    {
        if (const auto why = unexpected ("list_devices", args, {}); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices)
            return toolError ("This host has no rack.");

        juce::Array<juce::var> list;

        for (const auto& d : rackHost.devices())
            list.add (object ({ { "device", d.device }, { "kind", d.kind }, { "active", d.active }, { "position", d.position },
                                { "bypass", d.bypass }, { "input", orNull (d.input) } }));

        return answered (list);
    }

    openui::lang::ToolResult SixteenTools::listParameters (const juce::var& args) const
    {
        if (const auto why = unexpected ("list_parameters", args, { "device" }); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices || ! rackHost.parameters)
            return toolError ("This host has no rack.");

        const auto device = args["device"].isVoid() ? juce::String() : args["device"].toString();

        if (device.isNotEmpty() && device != "seq" && device != "master")
        {
            const auto rack = rackHost.devices();
            const auto found = std::find_if (rack.begin(), rack.end(), [&] (const RackDevice& d) { return d.device == device; });

            if (found == rack.end())
                return toolError ("list_parameters needs device to be pads, synth1 to synth3, fx1 to fx8, seq or master.");

            if (! found->active)
                return toolError (device + " is not on the rack; add it first.");
        }

        juce::Array<juce::var> list;

        for (const auto& p : rackHost.parameters (device))
            list.add (object ({ { "id", p.id }, { "name", p.name }, { "min", p.min }, { "max", p.max }, { "unit", orNull (p.unit) },
                                { "default", p.defaultValue } }));

        return answered (list);
    }

    /** The active rack device `tool`'s `device` argument names, or why there is none (pads, synth1-3, fx1-8; never the master). */
    std::variant<RackDevice, juce::String> SixteenTools::activeDevice (const juce::String& tool, const juce::var& args) const
    {
        const auto name = args["device"].toString();
        const auto rack = rackHost.devices();
        const auto found = std::find_if (rack.begin(), rack.end(), [&] (const RackDevice& d) { return d.device == name && d.kind != "master"; });

        if (found == rack.end())
            return tool + " needs device to be pads, synth1 to synth3 or fx1 to fx8.";

        if (! found->active)
            return name + " is not on the rack; add it first.";

        return *found;
    }

    openui::lang::ToolResult SixteenTools::moveDevice (const juce::var& args) const
    {
        if (const auto why = unexpected ("move_device", args, { "device", "position", "input" }); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices || ! rackHost.move)
            return toolError ("This host has no rack.");

        const auto found = activeDevice ("move_device", args);

        if (const auto* why = std::get_if<juce::String> (&found))
            return toolError (*why);

        const auto& device = std::get<RackDevice> (found);
        const auto position = wholeIn (args["position"], 1, 12);

        if (! position.has_value())
            return toolError ("move_device position must be a whole number from 1 to 12.");

        const auto input = args["input"].isVoid() ? juce::String() : args["input"].toString();

        if (input.isNotEmpty() && device.kind != "effect")
            return toolError ("move_device takes input only for an effect.");

        if (input.isNotEmpty() && ! rackHost.fxInputs.contains (input))
            return toolError ("move_device input must be one of " + rackHost.fxInputs.joinIntoString (", ") + ".");

        const auto now = rackHost.move (device.kind, device.slot, *position, input);

        if (now <= 0)
            return toolError ("move_device could not move " + device.device + ".");

        juce::String takes = input;

        for (const auto& d : rackHost.devices())   // what it takes now, as list_devices says it
            if (d.device == device.device)
                takes = d.input;

        return answered (object ({ { "device", device.device }, { "position", now }, { "input", orNull (takes) } }));
    }

    openui::lang::ToolResult SixteenTools::removeDevice (const juce::var& args) const
    {
        if (const auto why = unexpected ("remove_device", args, { "device" }); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices || ! rackHost.remove)
            return toolError ("This host has no rack.");

        const auto found = activeDevice ("remove_device", args);

        if (const auto* why = std::get_if<juce::String> (&found))
            return toolError (*why);

        const auto& device = std::get<RackDevice> (found);

        if (! rackHost.remove (device.kind, device.slot))
            return toolError ("remove_device could not remove " + device.device + ".");

        return answered (object ({ { "device", device.device }, { "removed", true } }));
    }

    openui::lang::ToolResult SixteenTools::addDevice (const juce::var& args) const
    {
        if (const auto why = unexpected ("add_device", args, { "kind", "position", "effect_type" }); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.devices || ! rackHost.activate)
            return toolError ("This host has no rack.");

        const auto kind = args["kind"].toString();

        if (kind != "pads" && kind != "synth" && kind != "effect")
            return toolError ("add_device needs kind to be pads, synth or effect.");

        const auto positionArg = args["position"];
        const auto position = positionArg.isVoid() ? std::optional<int> (0) : wholeIn (positionArg, 1, 12);

        if (! position.has_value())
            return toolError ("add_device position must be a whole number from 1 to 12.");

        const auto effectType = args["effect_type"].isVoid() ? juce::String() : args["effect_type"].toString();

        if (effectType.isNotEmpty() && kind != "effect")
            return toolError ("add_device takes effect_type only for an effect.");

        const auto rack = rackHost.devices();
        const RackDevice* free = nullptr;
        juce::Array<juce::var> replaceable;

        for (const auto& d : rack)
            if (d.kind == kind)
            {
                if (! d.active && free == nullptr)
                    free = &d;
                else if (d.active)
                    replaceable.add (d.device);
            }

        if (free == nullptr)
        {
            auto r = toolError ("Every " + kind + " slot is in use; remove one of these first: " + [&]
            {
                juce::StringArray names;

                for (const auto& v : replaceable)
                    names.add (v.toString());

                return names.joinIntoString (", ");
            }() + ".");
            r.data = object ({ { "replaceable", replaceable } });
            return r;
        }

        if (! rackHost.activate (kind, free->slot, *position, effectType))
            return toolError (effectType + " is not an effect Sixteen has; use EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive or Limiter.");

        for (const auto& d : rackHost.devices())
            if (d.device == free->device)
                return answered (object ({ { "device", d.device }, { "kind", d.kind }, { "slot", d.slot }, { "position", d.position } }));

        return toolError ("The rack lost " + free->device + ".");
    }

    openui::lang::ToolResult SixteenTools::setEffect (const juce::var& args) const
    {
        if (const auto why = unexpected ("set_effect", args, { "slot", "type" }); why.isNotEmpty())
            return toolError (why);

        if (! rackHost.activate)
            return toolError ("This host has no rack.");

        const auto slot = wholeIn (args["slot"], 1, 8);

        if (! slot.has_value())
            return toolError ("set_effect needs slot, a whole number from 1 to 8.");

        const auto types = "use EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive or Limiter.";
        const auto given = args["type"].isString() ? args["type"].toString().trim() : juce::String();

        if (given.isEmpty())
            return toolError (juce::String ("set_effect needs type; ") + types);

        static const juce::StringArray effectTypes { "EQ", "Compressor", "Delay", "Reverb", "Chorus", "Phaser", "Drive", "Limiter" };
        const auto index = effectTypes.indexOf (given, true);

        // The same call a Device's type makes: Engine::setEffectType writes a new type's defaults, crossfaded (the type it already has
        // changes nothing); an inactive slot is switched on.
        if (index < 0 || ! rackHost.activate ("effect", *slot, 0, effectTypes[index]))
            return toolError (given + " is not an effect Sixteen has; " + types);

        return answered (object ({ { "slot", *slot }, { "type", effectTypes[index] } }));
    }

    openui::lang::ToolResult SixteenTools::captureLoudness (const juce::var& args) const
    {
        if (const auto why = unexpected ("capture_loudness", args, {}); why.isNotEmpty())
            return toolError (why);

        if (! loudnessHost.capture)
            return toolError ("This host measures no loudness.");

        // A tenth, as a broadcast meter shows it; silence (-inf) is null, which JSON can hold.
        const auto tenth = [] (double v) { return std::isfinite (v) ? juce::var (std::round (v * 10.0) / 10.0) : juce::var(); };
        const auto list = [&tenth] (const std::vector<LoudnessPoint>& points)
        {
            juce::Array<juce::var> out;

            for (const auto& p : points)
                out.add (object ({ { "t", tenth (p.t) }, { "lufs", tenth (p.lufs) } }));

            return out;
        };

        const auto c = loudnessHost.capture();
        return answered (object ({ { "integrated", tenth (c.integrated) }, { "truePeak", tenth (c.truePeak) },
                                   { "history", list (c.history) }, { "loudest", list (c.loudest) } }));
    }
}
