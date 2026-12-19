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

    // The layout of docs/mockups/light/2-pads.html: the pad grid on the left, a column of titled Cards on its right. Each Card
    // opens with a CardTitle (the mockup's tiny tracked capitals) and holds one Stack of controls. The pad grid and the Knobs
    // keep their design size in a row (they never shrink), so the Cards take the room that is left. GROOVE is a column of
    // three controls, each at its natural width ("start"), so no fill-width switch shares a row with a fixed control.
    const char* const layoutStatements =
        "root = Stack([grid, side], \"row\")\n"
        "side = Stack([grooveCard, filterCard], \"column\")\n"
        "grooveCard = Card([CardTitle(\"Groove\"), grooveBody])\n"
        "grooveBody = Stack([swing, play, groove], \"column\", \"m\", \"start\")\n"
        "swing = Knob($seq_swing, \"Swing\")\n";

    /** The FILTERS Card: sixteen small cutoff Knobs in two rows of eight, in the pad grid's own order (9 to 16 on the top row,
        1 to 8 on the bottom, pad 1 at bottom left; PadGrid places a Pad by its number). A row wraps rather than overflows. */
    juce::String filterStatements()
    {
        juce::String out = "filterCard = Card([CardTitle(\"Filters\"), filters])\n"
                           "filters = Stack([row2, row1], \"column\", \"s\")\n";

        for (int row = 2; row >= 1; --row)
        {
            juce::StringArray names;

            for (int column = 1; column <= 8; ++column)
                names.add ("f" + juce::String ((row - 1) * 8 + column));

            out << "row" << row << " = Stack([" << names.joinIntoString (", ") << "], \"row\", \"xs\", \"start\", \"start\", true)\n";
        }

        for (int pad = 1; pad <= 16; ++pad)
            out << "f" << pad << " = Knob($pad" << pad << "_cutoff, \"Pad " << pad << "\", 0, 1, \"small\")\n";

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
        "wave = Waveform($sample)\n";
    // Only sixteenSamplesProgram() adds this line; the prompt never shows it, so no one can copy it into a follow-up and wipe the panel.
    const char* const samplesRootStatement = "root = Stack([sortBy, table, wave])\n";

    // Request 5, the layout of docs/mockups/light/3-synth.html: a synth is a Device, and its body is a column of three bands. Oscillator 1,
    // Oscillator 2 and Filter are Cards side by side; Envelope and Output (a Scope) are Cards in the next row; then a KEYS title and a
    // Keyboard across the whole width. Every Card opens with a CardTitle and holds one Stack of Knobs, each bound to its own parameter, so the
    // Knobs keep their design size and the Cards share what is left. Each oscillator Card also holds its waveform key group and the Filter Card
    // its filter-type group (Selects bound to the choice parameters). The Device carries starting settings (decision 023), applied once at its first placement.
    const char* const synthStatements =
        "bass = Device(\"synth\", 2, [synth], null, \"Bass\", {attack: 1500, osc2_detune: 12, osc2_level: -6})\n"
        "synth = Stack([voices, shape, keysTitle, keys], \"column\", \"m\")\n"
        "voices = Stack([osc1, osc2, filter], \"row\", \"m\")\n"
        "osc1 = Card([CardTitle(\"Oscillator 1\"), o1Wave, osc1Knobs])\n"
        "o1Wave = Select(\"o1Wave\", [SelectItem(\"Saw\", \"Saw\"), SelectItem(\"Square\", \"Square\"), SelectItem(\"Sine\", \"Sine\")], \"\", {}, $synth2_osc1_wave)\n"
        "osc1Knobs = Stack([o1Octave, o1Detune, o1Level], \"row\", \"m\", \"start\")\n"
        "o1Octave = Knob($synth2_osc1_octave, \"Octave\")\n"
        "o1Detune = Knob($synth2_osc1_detune, \"Detune\")\n"
        "o1Level = Knob($synth2_osc1_level, \"Level\")\n"
        "osc2 = Card([CardTitle(\"Oscillator 2\"), o2Wave, osc2Knobs])\n"
        "o2Wave = Select(\"o2Wave\", [SelectItem(\"Saw\", \"Saw\"), SelectItem(\"Square\", \"Square\"), SelectItem(\"Sine\", \"Sine\")], \"\", {}, $synth2_osc2_wave)\n"
        "osc2Knobs = Stack([o2Octave, o2Detune, o2Level], \"row\", \"m\", \"start\")\n"
        "o2Octave = Knob($synth2_osc2_octave, \"Octave\")\n"
        "o2Detune = Knob($synth2_osc2_detune, \"Detune\")\n"
        "o2Level = Knob($synth2_osc2_level, \"Level\")\n"
        "filter = Card([CardTitle(\"Filter\"), filterType, filterKnobs])\n"
        "filterType = Select(\"filterType\", [SelectItem(\"Low-pass\", \"Low-pass\"), SelectItem(\"Band\", \"Band\"), SelectItem(\"High\", \"High\")], \"\", {}, $synth2_filter)\n"
        "filterKnobs = Stack([cutoff, reso], \"row\", \"m\", \"start\")\n"
        "cutoff = Knob($synth2_cutoff, \"Cutoff\")\n"
        "reso = Knob($synth2_resonance, \"Reso\")\n"
        "shape = Stack([envelope, output], \"row\", \"m\")\n"
        "envelope = Card([CardTitle(\"Envelope\"), envKnobs])\n"
        "envKnobs = Stack([attack, decay, sustain, release], \"row\", \"m\", \"start\")\n"
        "attack = Knob($synth2_attack, \"Attack\")\n"
        "decay = Knob($synth2_decay, \"Decay\")\n"
        "sustain = Knob($synth2_sustain, \"Sustain\")\n"
        "release = Knob($synth2_release, \"Release\")\n"
        "output = Card([CardTitle(\"Output\"), scope])\n"
        "scope = Scope()\n"
        "keysTitle = CardTitle(\"Keys\")\n"
        "keys = Keyboard(\"synth2\")\n";

    // Request 6: one effect Device per effect, the lowest free effect slots. Each Device is a row of two Cards: the type's own Knobs, bound to
    // fx{n}_p1 ... and labelled by the type's meanings (dsp-spec 3.3.1, 3.3.2), then an Out Card with the Mix Knob (the bypass is the Device header's own switch). The
    // master meter is not a device: an Output Card (masterOut: the synth example already has an `output`) beside the Devices holds a Meter of the peak read-only variables and a Spectrum.
    const char* const effectsStatements =
        "eq = Device(\"effect\", 1, [eqBody], \"EQ\")\n"
        "eqBody = Stack([eqBands, eqOut], \"row\", \"m\")\n"
        "eqBands = Card([CardTitle(\"Bands\"), eqKnobs])\n"
        "eqKnobs = Stack([eqLowGain, eqLowFreq, eqMidGain, eqMidFreq, eqHighGain, eqHighFreq], \"row\", \"m\", \"start\")\n"
        "eqLowGain = Knob($fx1_p1, \"Low gain\")\n"
        "eqLowFreq = Knob($fx1_p2, \"Low freq\")\n"
        "eqMidGain = Knob($fx1_p3, \"Mid gain\")\n"
        "eqMidFreq = Knob($fx1_p4, \"Mid freq\")\n"
        "eqHighGain = Knob($fx1_p5, \"High gain\")\n"
        "eqHighFreq = Knob($fx1_p6, \"High freq\")\n"
        "eqOut = Card([CardTitle(\"Out\"), eqMix])\n"
        "eqMix = Knob($fx1_mix, \"Mix\")\n"
        "comp = Device(\"effect\", 2, [compBody], \"Compressor\")\n"
        "compBody = Stack([compKnobsCard, compOut], \"row\", \"m\")\n"
        "compKnobsCard = Card([CardTitle(\"Dynamics\"), compKnobs])\n"
        "compKnobs = Stack([compThreshold, compRatio, compAttack, compRelease, compMakeup], \"row\", \"m\", \"start\")\n"
        "compThreshold = Knob($fx2_p1, \"Threshold\")\n"
        "compRatio = Knob($fx2_p2, \"Ratio\")\n"
        "compAttack = Knob($fx2_p3, \"Attack\")\n"
        "compRelease = Knob($fx2_p4, \"Release\")\n"
        "compMakeup = Knob($fx2_p5, \"Make-up\")\n"
        "compOut = Card([CardTitle(\"Out\"), compMix])\n"
        "compMix = Knob($fx2_mix, \"Mix\")\n"
        "masterOut = Card([CardTitle(\"Output\"), meter, spectrum])\n"
        "meter = Meter($meter_peak_l, $meter_peak_r, \"Peak\")\n"
        "spectrum = Spectrum($spectrum)\n";

    // Request 7: one Card, against EBU R128 unless the person names another target. capture_loudness refreshes every 2 s, so the card,
    // the chart and the table follow the session; the LoudnessMeter shows the live readings. A null (silence) compares as 0: not ready.
    const char* const broadcastStatements =
        "broadcast = Card([CardTitle(\"Broadcast check: EBU R128\"), loudMeter, loudVerdict, loudChart, loudMoments])\n"
        "loud = Query(\"capture_loudness\", {}, {integrated: null, truePeak: null, history: [], loudest: []}, 2)\n"
        "loudMeter = LoudnessMeter($loudness_momentary, $loudness_shortterm, $loudness_integrated, $true_peak, \"Now\")\n"
        "loudReady = loud.integrated >= -23.5 && loud.integrated <= -22.5 && loud.truePeak <= -1\n"
        "loudVerdict = TextCallout(loudReady ? \"success\" : \"danger\", loudReady ? \"Ready for broadcast\" : \"Not ready yet\", "
        "\"Integrated \" + loud.integrated + \" LUFS, true peak \" + loud.truePeak + \" dBTP. Target: -23 LUFS integrated (within 0.5 LU), true peak -1 dBTP or lower.\")\n"
        "loudChart = LineChart(loud.history.t, [Series(\"Short-term LUFS\", loud.history.lufs)], \"linear\", \"Seconds\", \"LUFS\")\n"
        "loudMoments = Table([Col(\"Time (s)\", loud.loudest.t, \"number\"), Col(\"Short-term LUFS\", loud.loudest.lufs, \"number\")])\n";

    juce::String sixteenPreamble (const juce::var& kitManifest)
    {
        return "You build the panel of Sixteen, an instrument with sixteen drum pads. Pads are numbered 1 to 16; Pad(n) plays pad n's loaded sound.\n"
               "For a drum kit, write one PadGrid holding all sixteen Pads, the grid first and then one statement per pad in pad order:\n"
               "root = Stack([grid])\n"
               "grid = PadGrid([p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15, p16])\n"
               "p1 = Pad(1)\n"
               "A label is optional; leave it out to show the loaded sound's name. The loaded kit, by pad: "
             + kitByPad (kitManifest) + ".\n"
               "On every follow-up, when you write root again, list every top-level child root already has, in the same order, and then add the new ones, unless the person asks to move, replace or remove one. "
               "Remove a child only when the person asks you to remove it.\n"
               "A parameter's ID is its own $variable and needs no declaration: Knob($seq_swing, \"Swing\") is the swing, "
               "Knob($pad3_cutoff, \"Cutoff\") pad 3's filter cutoff (every pad has pad1_cutoff to pad16_cutoff; also pad{n}_level, pad{n}_pan, pad{n}_pitch). "
               "A bound Knob takes its range and unit from the parameter, so write no min or max for it. "
               "A Mutation runs only from a click (@Run in a Button's action), never on load.\n"
               "When a follow-up adds controls to the pads, keep the PadGrid statement (grid) and every Pad exactly as they are and write root again as a row Stack: "
               "the grid first, then a column Stack of Cards on its right, each Card opening with a CardTitle. Do not repeat the pads. "
               "A groove or swing request adds a GROOVE Card, a column of three controls top to bottom in this order, left-aligned: the Swing Knob, then a play control bound to $seq_play (a SwitchGroup holding a SwitchItem named seq_play, with a `$transport = {}` to bind it; "
               "in a DAW the host's transport starts and stops play and this switch does nothing, so label it \"Play (in a DAW, the host plays)\"), "
               "then a Button that writes a basic groove with set_pattern, one @Run per pad in an ordered Action, using the kit's kick (pad 1), snare (pad 3) and closed hat (pad 7). "
               "Swing moves the even steps, so give the hat every step. "
               "A filter request adds a FILTERS Card: sixteen small Knobs (the fifth argument \"small\", after a 0 and a 1 that a bound Knob ignores), one per pad, each bound to its own pad{n}_cutoff, "
               "in two rows of eight laid out as the pads are, pads 9 to 16 on the top row and 1 to 8 on the bottom. Both Cards together, beside the pads already on the panel:\n"
             + sixteenGrooveProgram()
             + "\nFor a \"1988 mode\" or lo-fi request, keep the pads and add a switch bound to $pads_lofi and a Progress that shows $pads_seconds_left out of 26 with a label: `"
             + juce::String (modeStatement) + "`, `" + lofiStatement + "` and `" + secondsStatement + "`. "
               "$pads_seconds_left is a read-only counter the host keeps (also $pads_seconds_used); never write to either, and never declare them. "
               "The 26 s limit on loaded samples is enforced by the pads_cap parameter: a second switch bound to $pads_cap turns it on, and until it is on a load past 26 s is not refused. "
               "To put a library sample on a pad, run the load_sample Mutation from a Button's @Run. "
               "To list or hear the library (\"show me every sample with its tempo and key\"), add a sortable Table of list_samples, a Play Button on every row and a Waveform of the row last played. "
               "sortBy, table and wave are root's children in a first request. On a follow-up they are added below what is already there: "
               "write the earlier root as its own statement named panel, with the same children, direction and order it had, and write root again as a column Stack: root = Stack([panel, sortBy, table, wave], \"column\"). "
               "That keeps the pads and every earlier Card, and puts the sort, the table and the waveform in a new row under them, never inside the pads' row. "
               "The statements below do not include root.\n"
               "Every sample plays, the loops (loop_*) too; a loop cannot go on a pad. audition_sample plays the sample through a preview player and a second click on the playing one stops it. "
               "A Mutation takes its arguments from $variables, so each row's Button sets $sample first and then runs the one `audition` Mutation:\n"
             + juce::String (samplesStatements)
             + "\nTo add a synth, an effect or the drum pads as a device of the rack, write a Device: Device(kind, slot, children, type?, name?, settings?), "
               "kind \"pads\" (slot 1), \"synth\" (slot 1 to 3) or \"effect\" (slot 1 to 8, with type EQ, Compressor, Delay, Reverb, Chorus, Phaser, Drive or Limiter), "
               "children one Stack of that device's controls. Its slot is switched on while the Device is in the panel and off when you remove its statement, so write it once, keep it when you edit the panel, "
               "and leave it out only to remove the device. Never write two Devices for one slot: take the lowest slot of its kind the panel does not already use. "
               "A new device goes after the last one in the chain. The settings object gives the device's own parameters their starting values, once, when the device is first placed (never again, so a person's later changes stand), "
               "except three keys that are edits to the rack: position (its place in the chain, from 1, the number in its header; the devices between shift one place), "
               "input (an effect's source, below) and bypass (true or false). Every Device header already has a Bypass switch, Up and Down keys and a Remove key, so never add your own. "
               "To move a device when the person asks, write its Device again with settings {position: k} and re-send root with that Device moved to the same place among the Devices, so the panel shows the order the sound takes; "
               "for an effect, a new input moves what it hears instead: \"move the delay before the synth's filter\" is {input: \"Synth 2 pre-filter\"} for synth 2. "
               "To bypass one, write {bypass: true} in its settings ({bypass: false} to bring it back). To remove one, leave its Device statement out (and out of root). "
               "In an edit, write only the statements you change: a Device statement you re-send re-applies its settings position, input and bypass, even with the same values, so re-send a Device only to change it. For other keys: "
               "its keys are the parameter's name after the device prefix (for synth 2, attack is synth2_attack and osc2_detune is synth2_osc2_detune), its values are in the parameter's own units (attack in ms, detune in cents, level in dB), "
               "and a choice is its text; write null for type when the device has none. A synth's second oscillator starts silent (osc2_level at its minimum): a request for two detuned oscillators "
               "sets osc2_level and osc2_detune in settings and offers synth{n}_osc1_detune and synth{n}_osc2_detune, with synth{n}_attack, synth{n}_cutoff and the rest of the synth's parameters as Knobs. "
               "A synth's panel is a column inside its Device: Oscillator 1, Oscillator 2 and Filter as Cards side by side (each oscillator a waveform Select bound to synth{n}_osc1_wave or synth{n}_osc2_wave, with Saw, Square and Sine, above its octave, detune and level Knobs; the filter a Select bound to synth{n}_filter, with Low-pass, Band and High, above cutoff and resonance), "
               "then Envelope (attack, decay, sustain, release) beside an Output Card holding a Scope() of the recent output, then a Keys title above a Keyboard(\"synth{n}\") that plays only that synth. "
               "Scope and Keyboard take no sizes: they fill their row. Add the Device to root's Stack beside what is already there. A bass synth, two detuned oscillators, slow attack:\n"
             + sixteenSynthProgram()
             + "\nAn effect's controls are its slot's six generic parameters, fx{n}_p1 to fx{n}_p6, whose meaning depends on the type; label each Knob with that meaning and never bind a setting the type does not use (its Knob would do nothing; the list below is every one each type uses). "
               "EQ: p1 low gain, p2 low freq, p3 mid gain, p4 mid freq, p5 high gain, p6 high freq. Compressor: p1 threshold, p2 ratio, p3 attack, p4 release, p5 make-up. "
               "Delay: p1 time, p2 feedback, p3 damping, p4 sync, p5 ping-pong. Reverb: p1 room size, p2 damping, p3 width, p4 freeze. "
               "Chorus: p1 rate, p2 depth, p3 centre delay, p4 feedback. Phaser: p1 rate, p2 depth, p3 centre frequency, p4 feedback. "
               "Drive: p1 drive, p2 tone, p3 output trim. Limiter: p1 threshold, p2 release. "
               "Every effect also has fx{n}_mix (a Mix Knob); its bypass is the switch in the Device header. "
               "What an effect hears is its fx{n}_input, a choice: \"Auto\" (the device directly above it in the chain, the default), \"Pads\", \"Synth 1\", \"Synth 2\", \"Synth 3\", "
               "\"Synth 1 pre-filter\", \"Synth 2 pre-filter\", \"Synth 3 pre-filter\" (a synth before its filter), \"Fx 1\", \"Fx 2\", \"Fx 3\", \"Fx 4\", \"Fx 5\", \"Fx 6\", \"Fx 7\", \"Fx 8\" "
               "(another effect's output) or \"Input\" (the audio coming into the effect plugin). For an effect on one device, such as reverb for the drums or a delay on the bass, "
               "give the Device settings {input: \"Pads\"} or {input: \"Synth 2\"} (the synth's own slot), write it in root's Stack directly under the device it serves, and set its position to match, one more than that device's: {input: \"Pads\", position: 2}. "
               "An effect hears one source and a source feeds one effect: one effect on two instruments at once, or one instrument into two effects side by side, comes in a later version of Sixteen. "
               "Say so, and offer a chain instead (the second effect takes the first, {input: \"Fx 1\"}) or two separate effects, one for each instrument. "
               "Every effect's header shows what it hears, from the rack itself; never write that line. "
               "The effect Device sets its type, and with it that type's starting values. Leave settings off an effect unless the person asks for a particular value; for an effect, settings p1 to p6 are from 0 to 1, not in the type's units (mix is in %). "
               "To change an effect's type from a button, run the set_effect Mutation from the Button's @Run; its header and Knob labels keep the type they were written for, "
               "so put such a button only where those labels still fit, and otherwise write a new Device with the new type. "
               "An effect's panel is a row inside its Device: a Card of the type's Knobs, then an Out Card with Mix. "
               "An output meter is not a device: an Output Card holding Meter($meter_peak_l, $meter_peak_r, \"Peak\") shows the master output's level (Meter($meter_rms_l, $meter_rms_r, \"Average\") its average), "
               "and a Spectrum($spectrum) under it shows its frequencies when the person asks for a spectrum or an analyser, or wants to see the EQ work. "
               "These are read-only values the host keeps: never declare or write them. Add the Devices and masterOut to root's Stack after what is already there. "
               "Three-band EQ, a compressor and an output meter:\n"
             + sixteenEffectsProgram()
             + "\nFor \"is this ready for broadcast?\" or any loudness check, add a broadcast Card to root's Stack after what is already there: a Query of capture_loudness "
               "(it answers { integrated, truePeak, history: [{ t, lufs }], loudest: [{ t, lufs }] }, integrated in LUFS and truePeak, the highest since the session began, in dBTP; null means silence so far), "
               "refreshed every 2 seconds, a LoudnessMeter of $loudness_momentary, $loudness_shortterm, $loudness_integrated and $true_peak (read-only values the host keeps: never declare or write them), "
               "a TextCallout that passes or fails against a stated target, a LineChart of the short-term history and a Table of the loudest moments. "
               "The target is EBU R128 broadcast unless the person names another: -23 LUFS integrated within 0.5 LU and true peak -1 dBTP or lower; name the target on the card. "
               "If the person names another target (for example ATSC A/85: -24 LKFS within 2 dB, true peak -2 dBTP), use its numbers in the test and the card's words. A loudness check:\n"
             + sixteenBroadcastProgram()
             + "\nSay \"1988 mode\" or \"lo-fi\" in the panel's words, never a product's name.";
    }
}

juce::String sixteenGrooveProgram()
{
    return juce::String (layoutStatements) + transportStatement + "\n" + playStatement + "\n" + grooveStatements + "\n" + filterStatements();
}

juce::String sixteenSamplesProgram()
{
    return juce::String (samplesStatements) + samplesRootStatement;
}

juce::String sixteenSynthProgram()
{
    return synthStatements;
}

juce::String sixteenEffectsProgram()
{
    return effectsStatements;
}

juce::String sixteenBroadcastProgram()
{
    return broadcastStatements;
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

    const auto noArguments = jsonObject ({ { "type", "object" }, { "properties", jsonObject ({}) }, { "additionalProperties", false } });
    const auto text = jsonObject ({ { "type", "string" } });
    const auto effectTypes = juce::Array<juce::var> { "EQ", "Compressor", "Delay", "Reverb", "Chorus", "Phaser", "Drive", "Limiter" };

    const auto listModules = jsonObject ({
        { "name", "list_modules" },
        { "description", "List every slot of the rack: { device, kind, active, type }. device is pads, synth1 to synth3, fx1 to fx8 or master; type is an effect's." },
        { "inputSchema", noArguments } });

    const auto listParameters = jsonObject ({
        { "name", "list_parameters" },
        { "description", "List the parameters of the devices that are on: { id, name, min, max, unit, default }. device (pads, synth1 to synth3, fx1 to fx8, seq or master) limits it to one. "
                         "An id is the $variable a Knob or switch binds to." },
        { "inputSchema", jsonObject ({ { "type", "object" }, { "properties", jsonObject ({ { "device", text } }) }, { "additionalProperties", false } }) } });

    const auto listDevices = jsonObject ({
        { "name", "list_devices" },
        { "description", "List the rack: { device, kind, active, position, bypass, input } for pads, synth1 to synth3 and fx1 to fx8. position is the place in the chain, from 1." },
        { "inputSchema", noArguments } });

    const auto addDevice = jsonObject ({
        { "name", "add_device" },
        { "description", "For a button: switch on the lowest free slot of a kind. It answers { device, kind, slot, position }. With no free slot it fails and names the devices of that kind that could be removed. "
                         "A request for a device is a Device in the panel, not this tool." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "kind", jsonObject ({ { "type", "string" }, { "enum", juce::Array<juce::var> { "pads", "synth", "effect" } } }) },
                                                                      { "position", integer (1, 12) },
                                                                      { "effect_type", jsonObject ({ { "type", "string" }, { "enum", effectTypes } }) } }) },
                                       { "required", juce::Array<juce::var> { "kind" } },
                                       { "additionalProperties", false } }) } });

    const auto setEffect = jsonObject ({
        { "name", "set_effect" },
        { "description", "For a button: set effect slot 1 to 8's type, crossfaded, with that type's starting values, and switch the slot on if it is off. It answers { slot, type }. "
                         "A request for an effect is a Device in the panel, not this tool." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "slot", integer (1, 8) },
                                                                      { "type", jsonObject ({ { "type", "string" }, { "enum", effectTypes } }) } }) },
                                       { "required", juce::Array<juce::var> { "slot", "type" } },
                                       { "additionalProperties", false } }) } });

    const auto rackDevices = juce::Array<juce::var> { "pads", "synth1", "synth2", "synth3", "fx1", "fx2", "fx3", "fx4", "fx5", "fx6", "fx7", "fx8" };
    const auto fxInputs = juce::Array<juce::var> { "Auto", "Pads", "Synth 1", "Synth 2", "Synth 3", "Synth 1 pre-filter", "Synth 2 pre-filter", "Synth 3 pre-filter",
                                                   "Fx 1", "Fx 2", "Fx 3", "Fx 4", "Fx 5", "Fx 6", "Fx 7", "Fx 8", "Input" };

    const auto moveDevice = jsonObject ({
        { "name", "move_device" },
        { "description", "For a button: move a device that is on the rack to position (from 1; past the end is the end); the devices between shift one place and the sound follows. "
                         "input, for an effect only, also sets what it hears. It answers { device, position, input }." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "device", jsonObject ({ { "type", "string" }, { "enum", rackDevices } }) },
                                                                      { "position", integer (1, 12) },
                                                                      { "input", jsonObject ({ { "type", "string" }, { "enum", fxInputs } }) } }) },
                                       { "required", juce::Array<juce::var> { "device", "position" } },
                                       { "additionalProperties", false } }) } });

    const auto removeDevice = jsonObject ({
        { "name", "remove_device" },
        { "description", "For a button: take a device off the rack (it fades out; the devices after it move up one). Its panel stays, collapsed, until you remove its statement. "
                         "It answers { device, removed: true }. A request to remove a device is leaving its Device out of the panel, not this tool." },
        { "inputSchema", jsonObject ({ { "type", "object" },
                                       { "properties", jsonObject ({ { "device", jsonObject ({ { "type", "string" }, { "enum", rackDevices } }) } }) },
                                       { "required", juce::Array<juce::var> { "device" } },
                                       { "additionalProperties", false } }) } });

    const auto captureLoudness = jsonObject ({
        { "name", "capture_loudness" },
        { "description", "Measure the master output's loudness so far this session (BS.1770): { integrated, truePeak, history: [{ t, lufs }], loudest: [{ t, lufs }] }. "
                         "integrated is in LUFS, truePeak the highest true peak in dBTP, both null while there has been only silence; history is the short-term loudness once a second "
                         "(t in seconds, the last hour), loudest the five highest short-term moments at least 3 s apart, in time order. Numbers are to 0.1." },
        { "inputSchema", noArguments } });

    return juce::Array<juce::var> { listSamples, triggerPad, setPattern, loadSample, auditionSample, listModules, listParameters, listDevices, addDevice, setEffect,
                                    moveDevice, removeDevice, captureLoudness };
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
