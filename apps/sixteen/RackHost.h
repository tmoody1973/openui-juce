#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <vector>

namespace sixteen
{
    /** One slot of the rack as the host sees it. `device` is its saved-state name ("pads", "synth2", "fx5", "master"); `kind` is
        "pads", "synth", "effect" or "master"; `slot` counts from 1 within its kind. `input` and `type` are empty when they do not apply. */
    struct RackDevice
    {
        juce::String device, kind, input, type;
        /** An effect's source as the engine applied it (decision 024): Engine::effectHears' name ("Pads", "Synth 2", "Synth 1 pre-filter",
            "Fx 3", "Input"); empty when it gets silence, is not routed, or is not an effect. */
        juce::String heard;
        int slot = 1, position = 0;
        bool active = false, bypass = false;
    };

    /** One parameter of an active device, as list_parameters answers it. */
    struct RackParameter
    {
        juce::String id, name, unit;
        double min = 0.0, max = 1.0, defaultValue = 0.0;
    };

    /** What the rack tools need from the host, so the tools never depend on dsp_core. All optional: a null host refuses. */
    struct RackHost
    {
        /** Every slot, in rack order: pads, synth 1-3, effect 1-8, then the master. */
        std::function<std::vector<RackDevice>()> devices;

        /** The parameters of one device (`device` empty: every active one, with the sequencer and master). */
        std::function<std::vector<RackParameter> (const juce::String& device)> parameters;

        /** Switches an inactive slot on at `position` (0: after the last active device) and sets an effect's type (empty: keep it).
            False when the type is unknown. */
        std::function<bool (const juce::String& kind, int slot, int position, const juce::String& effectType)> activate;

        /** The fx{n}_input choice names, in order ("Auto", "Pads", "Synth 1", ... "Input"). */
        juce::StringArray fxInputs;

        /** S9: moves an active device to `position` (clamped to the rack), the devices between shifting one place; with `input`
            (an effect only, one of fxInputs) also sets what it takes. Answers its new position, 0 when it refused. */
        std::function<int (const juce::String& kind, int slot, int position, const juce::String& input)> move;

        /** S9: takes an active device off the rack (a 20 ms fade); the devices after it move up one. False when it refused. */
        std::function<bool (const juce::String& kind, int slot)> remove;
    };

    /** Decision 024: what an effect hears in the engine's applied routing. `name` is the engine's name for the source ("Pads",
        "Synth 2", "Synth 1 pre-filter", "Fx 3", "Input"), `kind` and `slot` the device behind it ("pads", "synth", "effect"; empty
        for the plugin's input); `silence` is the engine's diagnostic when the effect gets silence. All empty when it is not routed. */
    struct EffectSource
    {
        juce::String kind;
        int slot = 0;
        bool preFilter = false;
        juce::String name, silence;
    };
}
