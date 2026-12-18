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
    };
}
