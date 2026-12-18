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

    const char* const transportStatement = "$transport = {}";
    const char* const playStatement = "play = SwitchGroup(\"transport\", [SwitchItem(\"Play\", \"\", \"seq_play\")], \"clear\", $transport)";
    const char* const grooveStatements =
        "kick = Mutation(\"set_pattern\", {pad: 1, steps: [112, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0]})\n"
        "snare = Mutation(\"set_pattern\", {pad: 3, steps: [0, 0, 0, 0, 112, 0, 0, 0, 0, 0, 0, 0, 112, 0, 0, 0]})\n"
        "hat = Mutation(\"set_pattern\", {pad: 7, steps: [90, 60, 90, 60, 90, 60, 90, 60, 90, 60, 90, 60, 90, 60, 90, 60]})\n"
        "groove = Button(\"Basic groove\", Action([@Run(kick), @Run(snare), @Run(hat)]))";

    juce::String sixteenPreamble (const juce::var& kitManifest)
    {
        return "You build the panel of Sixteen, an instrument with sixteen drum pads. Pads are numbered 1 to 16; Pad(n) plays pad n's loaded sound.\n"
               "For a drum kit, write one PadGrid holding all sixteen Pads, the grid first and then one statement per pad in pad order:\n"
               "root = Stack([grid])\n"
               "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n"
               "p1 = Pad(1)\n"
               "A label is optional; leave it out to show the loaded sound's name. The loaded kit, by pad: "
             + kitByPad (kitManifest) + ".\n"
               "A parameter's ID is its own $variable and needs no declaration: Knob($seq_swing, \"Swing\") is the swing, "
               "Knob($pad3_cutoff, \"Cutoff\") pad 3's filter cutoff (every pad has pad1_cutoff to pad16_cutoff; also pad{n}_level, pad{n}_pan, pad{n}_pitch). "
               "A bound Knob takes its range and unit from the parameter, so write no min or max for it. "
               "For a filter on every pad write sixteen Knobs, one per pad, each bound to its own pad{n}_cutoff, in one wrapping row Stack so they sit compactly.\n"
               "A Mutation runs only from a click (@Run in a Button's action), never on load. "
               "For a groove or swing request, keep the pads already on the panel and add two things. "
               "First a play control bound to $seq_play: `" + juce::String (transportStatement) + "` and `" + juce::String (playStatement) + "`; "
               "in a DAW the host's transport starts and stops play and this switch does nothing, so label it \"Play (in a DAW, the host plays)\". "
               "Second a Button that writes a basic groove with set_pattern, one @Run per pad in an ordered Action, using the kit's kick (pad 1), snare (pad 3) and closed hat (pad 7). "
               "Swing moves the even steps, so give the hat every step:\n"
             + juce::String (grooveStatements);
    }
}

juce::String sixteenGrooveProgram()
{
    return juce::String (transportStatement) + "\n" + playStatement + "\n" + grooveStatements + "\n";
}

juce::var sixteenLibrarySpec (const openui::render::ComponentRegistry& registry)
{
    const auto spec = registry.librarySpec ("Stack");
    auto* out = new juce::DynamicObject();
    out->setProperty ("id", "sixteen");
    out->setProperty ("version", "0.8.0");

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

    auto steps = jsonObject ({ { "type", "array" }, { "minItems", 16 }, { "maxItems", 16 },
                               { "items", jsonObject ({ { "oneOf", juce::Array<juce::var> { integer (0, 127), jsonObject ({ { "type", "boolean" } }) } } }) } });

    const auto setPattern = jsonObject ({
        { "name", "set_pattern" },
        { "description", "Write one pad's sixteen-step pattern. Each step is a velocity from 1 to 127, or 0 for off (true plays at 100, false is off). "
                         "It plays when the sequencer runs; the sequencer starts with seq_play." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "pad", integer (1, 16) }, { "steps", steps } }) },
                                       { "required", juce::Array<juce::var> { "pad", "steps" } },
                                       { "additionalProperties", false } }) } });

    return juce::Array<juce::var> { listSamples, triggerPad, setPattern };
}

juce::var sixteenPromptOptions (const juce::var& kitManifest)
{
    return jsonObject ({ { "preamble", sixteenPreamble (kitManifest) },
                         { "toolCalls", true },
                         { "bindings", true },
                         { "editMode", true },
                         { "tools", sixteenToolDescriptors() } });
}

juce::String sixteenSystemPrompt (const openui::render::ComponentRegistry& registry, const juce::var& kitManifest)
{
    return openui::lang::generateSystemPrompt (sixteenLibrarySpec (registry), sixteenPromptOptions (kitManifest));
}
