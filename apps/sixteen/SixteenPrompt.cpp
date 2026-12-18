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

    // The layout of docs/mockups/light/2-pads.html: the pad grid on the left, a column of titled Cards on its right. A Card's
    // children are limited to a list of components that has no Knob or Switch, so each Card holds an InlineHeader (the standard
    // compact heading for inside a card; no standard component prints the mockup's tiny capitals, so the titles are written in
    // capitals) and one Stack of controls.
    const char* const layoutStatements =
        "root = Stack([grid, side], \"row\")\n"
        "side = Stack([grooveCard, filterCard], \"column\")\n"
        "grooveCard = Card([InlineHeader(\"GROOVE\"), grooveBody])\n"
        "grooveBody = Stack([play, swing, groove], \"row\", \"l\", \"end\")\n"
        "swing = Knob($seq_swing, \"Swing\")\n";

    /** The FILTERS Card: sixteen cutoff Knobs in four rows of four, in the pad grid's own order (13 to 16 on the top row,
        1 to 4 on the bottom; PadGrid places a Pad by its number). */
    juce::String filterStatements()
    {
        juce::String out = "filterCard = Card([InlineHeader(\"FILTERS\"), filters])\n"
                           "filters = Stack([row4, row3, row2, row1], \"column\", \"s\")\n";

        for (int row = 4; row >= 1; --row)
        {
            juce::StringArray names;

            for (int column = 1; column <= 4; ++column)
                names.add ("f" + juce::String ((row - 1) * 4 + column));

            out << "row" << row << " = Stack([" << names.joinIntoString (", ") << "], \"row\", \"s\")\n";
        }

        for (int pad = 1; pad <= 16; ++pad)
            out << "f" << pad << " = Knob($pad" << pad << "_cutoff, \"Pad " << pad << "\")\n";

        return out;
    }

    const char* const modeStatement = "$mode = {}";
    const char* const lofiStatement = "lofi = SwitchGroup(\"mode\", [SwitchItem(\"1988 mode\", \"\", \"pads_lofi\")], \"clear\", $mode)";
    const char* const secondsStatement = "seconds = Progress($pads_seconds_left, 26, \"Seconds left\")";

    // Request 4: a sortable Table of list_samples, a Play Button per row and a Waveform of the row last played. A Mutation is a
    // named statement that reads its arguments from $variables, so a row's button first sets $sample and then runs `audition`.
    const char* const samplesStatements =
        "$sortField = \"name\"\n"
        "$sample = \"\"\n"
        "samples = Query(\"list_samples\", {}, [])\n"
        "audition = Mutation(\"audition_sample\", {name: $sample})\n"
        "sorted = @Sort(samples, $sortField, \"asc\")\n"
        "sortBy = Select(\"sort\", [SelectItem(\"name\", \"Name\"), SelectItem(\"tempo\", \"Tempo\"), SelectItem(\"key\", \"Key\"), SelectItem(\"seconds\", \"Length\")], \"Sort by\", {}, $sortField)\n"
        "table = Table([Col(\"Sample\", sorted.name), Col(\"Seconds\", sorted.seconds, \"number\"), Col(\"Tempo\", sorted.tempo, \"number\"), Col(\"Key\", sorted.key), "
        "Col(\"Play\", @Each(sorted, \"s\", Button(\"Play\", Action([@Set($sample, s.name), @Run(audition)]), \"secondary\", \"normal\", \"small\")))])\n"
        "wave = Waveform($sample)\n"
        "root = Stack([sortBy, table, wave])\n";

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
               "A Mutation runs only from a click (@Run in a Button's action), never on load.\n"
               "When a follow-up adds controls to the pads, keep the PadGrid statement (grid) and every Pad exactly as they are and write root again as a row Stack: "
               "the grid first, then a column Stack of Cards on its right, each Card opening with an InlineHeader in capitals. Do not repeat the pads. "
               "A groove or swing request adds a GROOVE Card: a play control bound to $seq_play (a SwitchGroup holding a SwitchItem named seq_play, with a `$transport = {}` to bind it; "
               "in a DAW the host's transport starts and stops play and this switch does nothing, so label it \"Play (in a DAW, the host plays)\"), "
               "the Swing Knob, and a Button that writes a basic groove with set_pattern, one @Run per pad in an ordered Action, using the kit's kick (pad 1), snare (pad 3) and closed hat (pad 7). "
               "Swing moves the even steps, so give the hat every step. "
               "A filter request adds a FILTERS Card: sixteen Knobs, one per pad, each bound to its own pad{n}_cutoff, in four rows of four laid out as the pads are, "
               "pads 13 to 16 on the top row and 1 to 4 on the bottom. Both Cards together, beside the pads already on the panel:\n"
             + sixteenGrooveProgram()
             + "\nFor a \"1988 mode\" or lo-fi request, keep the pads and add a switch bound to $pads_lofi and a Progress that shows $pads_seconds_left out of 26 with a label: `"
             + juce::String (modeStatement) + "`, `" + lofiStatement + "` and `" + secondsStatement + "`. "
               "$pads_seconds_left is a read-only counter the host keeps (also $pads_seconds_used); never write to either, and never declare them. "
               "The 26 s limit on loaded samples is enforced by the pads_cap parameter: a second switch bound to $pads_cap turns it on, and until it is on a load past 26 s is not refused. "
               "To put a library sample on a pad, run the load_sample Mutation from a Button's @Run. "
               "To list or hear the library (\"show me every sample with its tempo and key\"), replace the panel with a sortable Table of list_samples, a Play Button on every row and a Waveform of the row last played. "
               "Every sample plays, the loops (loop_*) too; a loop cannot go on a pad. audition_sample plays the sample through a preview player and a second click on the playing one stops it. "
               "A Mutation takes its arguments from $variables, so each row's Button sets $sample first and then runs the one `audition` Mutation:\n"
             + sixteenSamplesProgram()
             + "\nSay \"1988 mode\" or \"lo-fi\" in the panel's words, never a product's name.";
    }
}

juce::String sixteenGrooveProgram()
{
    return juce::String (layoutStatements) + transportStatement + "\n" + playStatement + "\n" + grooveStatements + "\n" + filterStatements();
}

juce::String sixteenSamplesProgram()
{
    return samplesStatements;
}

juce::String sixteenLofiProgram()
{
    return juce::String (modeStatement) + "\n" + lofiStatement + "\n" + secondsStatement + "\n";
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

    const auto loadSample = jsonObject ({
        { "name", "load_sample" },
        { "description", "Load one library sample (a name from list_samples) onto a pad, replacing what it held. It answers { pad, name, seconds }. "
                         "While the 26 s limit (pads_cap) is on it refuses a load that would pass 26 s of loaded samples and answers the seconds needed and the seconds remaining." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "pad", integer (1, 16) }, { "name", jsonObject ({ { "type", "string" } }) } }) },
                                       { "required", juce::Array<juce::var> { "pad", "name" } },
                                       { "additionalProperties", false } }) } });

    const auto auditionSample = jsonObject ({
        { "name", "audition_sample" },
        { "description", "Play one library sample (a name from list_samples, a kit sound or a loop) through the preview player, once, at its own pitch and level. "
                         "It answers { name, seconds }. Sending null, or the name that is playing, stops it and answers { stopped: true }. It loads nothing onto a pad." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "name", jsonObject ({ { "type", juce::Array<juce::var> { "string", "null" } } }) } }) },
                                       { "required", juce::Array<juce::var> { "name" } },
                                       { "additionalProperties", false } }) } });

    return juce::Array<juce::var> { listSamples, triggerPad, setPattern, loadSample, auditionSample };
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
