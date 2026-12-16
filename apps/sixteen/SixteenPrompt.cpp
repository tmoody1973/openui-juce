#include "SixteenPrompt.h"

#include <openui_audio/openui_audio.h>

#include <map>

namespace
{
    juce::var jsonObject (std::initializer_list<std::pair<const char*, juce::var>> properties)
    {
        auto* object = new juce::DynamicObject();

        for (const auto& [name, value] : properties)
            object->setProperty (name, value);

        return juce::var (object);
    }

    /** "1 Kick deep, 2 Kick punch, ...": every manifest file that sits on a pad, in pad order. */
    juce::String kitByPad (const juce::var& kitManifest)
    {
        std::map<int, juce::String> byPad;

        if (const auto* files = kitManifest["files"].getArray())
            for (const auto& file : *files)
                if (! file["pad"].isVoid())
                    byPad[(int) file["pad"] + 1] = openui::audio::kitDisplayName (file["name"].toString());

        juce::StringArray entries;

        for (const auto& [pad, name] : byPad)
            entries.add (juce::String (pad) + " " + name);

        return entries.joinIntoString (", ");
    }

    juce::String sixteenPreamble (const juce::var& kitManifest)
    {
        return "You build the panel of Sixteen, an instrument with sixteen drum pads. Pads are numbered 1 to 16; Pad(n) plays pad n's loaded sound.\n"
               "For a drum kit, write one PadGrid holding all sixteen Pads, the grid first and then one statement per pad in pad order:\n"
               "root = Stack([grid])\n"
               "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n"
               "p1 = Pad(1)\n"
               "A label is optional; leave it out to show the loaded sound's name. The loaded kit, by pad: "
             + kitByPad (kitManifest) + ".";
    }
}

juce::var sixteenLibrarySpec (const openui::render::ComponentRegistry& registry)
{
    const auto spec = registry.librarySpec ("Stack");
    auto* out = new juce::DynamicObject();
    out->setProperty ("id", "sixteen");
    out->setProperty ("version", "0.7.0");

    for (const auto& p : spec.getDynamicObject()->getProperties())
        out->setProperty (p.name, p.value);

    return juce::var (out);
}

juce::var sixteenToolDescriptors()
{
    const auto integer = [] (int minimum, int maximum)
    {
        return jsonObject ({ { "type", "integer" }, { "minimum", minimum }, { "maximum", maximum } });
    };

    auto velocity = integer (1, 127);
    velocity.getDynamicObject()->setProperty ("default", 100);

    const auto listSamples = jsonObject ({
        { "name", "list_samples" },
        { "description", "List the loaded sample library: each file's name, length in seconds, tempo and key (null when unknown)." },
        { "inputSchema", jsonObject ({ { "type", "object" }, { "properties", jsonObject ({}) }, { "additionalProperties", false } }) } });

    const auto triggerPad = jsonObject ({
        { "name", "trigger_pad" },
        { "description", "Play one pad now, as if it were hit." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "pad", integer (1, 16) }, { "velocity", velocity } }) },
                                       { "required", juce::Array<juce::var> { "pad" } },
                                       { "additionalProperties", false } }) } });

    return juce::Array<juce::var> { listSamples, triggerPad };
}

juce::var sixteenPromptOptions (const juce::var& kitManifest)
{
    return jsonObject ({ { "preamble", sixteenPreamble (kitManifest) },
                         { "toolCalls", true },
                         { "bindings", true },
                         { "editMode", false },
                         { "tools", sixteenToolDescriptors() } });
}

juce::String sixteenSystemPrompt (const openui::render::ComponentRegistry& registry, const juce::var& kitManifest)
{
    return openui::lang::generateSystemPrompt (sixteenLibrarySpec (registry), sixteenPromptOptions (kitManifest));
}
