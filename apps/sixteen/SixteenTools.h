#pragma once

#include "LoudnessHost.h"
#include "RackHost.h"
#include "SampleHost.h"

#include <openui_juce/openui_juce.h>

#include <array>
#include <functional>
#include <memory>
#include <variant>

namespace sixteen
{
    /** Sixteen's tools for generated panels (R7), with exactly the inputs sixteenToolDescriptors() teaches:
        `list_samples {}` answers `[{ name, seconds, tempo, key }]` for every manifest file (null where the manifest has none);
        `trigger_pad { pad: 1-16, velocity: 1-127 = 100 }` posts the note-on, then the note-off at once, and answers
        `{ pad, velocity }`; `set_pattern { pad: 1-16, steps: 16 numbers 0-127, 0 = off }` (true and false read as 100 and 0)
        hands the pad's sixteen steps to `setPattern` and answers `{ pad, steps: <count on> }`;
        `load_sample { pad: 1-16, name }` loads library sample `name` onto the pad through the host's loader thread and answers
        later, on the message thread, `{ pad, name, seconds }`; a refusal (an unknown name, a bad pad, the 26 s limit) carries
        `neededSeconds` and `remainingSeconds` (always max (0, 26 - used)) in its data and its numbers in its message. `audition_sample { name: string | null }` plays library sample `name` (a kit sound or a loop) through the host's preview player and answers
        later, on the message thread, `{ name, seconds }`; `{ name: null }`, or the name already playing, stops it and answers `{ stopped: true }`. `list_modules {}` answers `[{ device, kind, active, type }]` for every slot and the master (`type` is an effect's, else null);
        `list_devices {}` answers `[{ device, kind, active, position, bypass, input }]` for the twelve rack slots (`input` an effect's, else null);
        `list_parameters { device? }` answers `[{ id, name, min, max, unit, default }]` for one active device ("pads", "synth2", "fx5", "seq",
        "master"), or for every active device, the sequencer and the master; `add_device { kind, position?, effect_type? }` switches the lowest
        free slot of `kind` ("pads", "synth", "effect") on and answers `{ device, kind, slot, position }`; with no free slot it is a tool-error
        whose data carries `replaceable`, the devices of that kind that could be removed; `set_effect { slot: 1-8, type }` sets effect slot `slot`'s type
        by name through RackHost::activate (Engine::setEffectType: a new type's defaults, crossfaded; the type the slot already has changes nothing; an inactive
        slot is switched on) and answers `{ slot, type }` with the canonical type name. `move_device { device, position: 1-12, input? }` (S9) moves an active
        device ("pads", "synth2", "fx5") to `position`, clamped to the rack, the devices between shifting one place, and with `input` (an effect only, one
        of the fx input choices: "Pads", "Synth 1", "Synth 1 pre-filter", "Fx 3", ...) sets what it takes; it answers `{ device, position, input }`.
        `remove_device { device }` (S9) takes an active device off the rack (a 20 ms fade; the devices after it move up one) and answers `{ device, removed: true }`.
        `capture_loudness {}` answers `{ integrated, truePeak, history: [{ t, lufs }],
        loudest: [{ t, lufs }] }` from the host's LoudnessHost, every number to 0.1 (silence is null, never -inf; no loudness range: dsp-spec 3.6 does not measure it). Bad input answers `{ ok = false, code "tool-error", message }`. Runs on the Runtime's thread (the
        message thread); `post` is the engine's lock-free note inbox (Engine::postNote) and returns false when it refused. */
    class SixteenTools final : public openui::lang::ToolProvider
    {
    public:
        /** `pad` is 1 to 16; `setPattern` returns false when it refused (a null one refuses every call). */
        using SetPattern = std::function<bool (int pad, const std::array<int, 16>& velocities)>;

        SixteenTools (std::function<bool (int note, int velocity)> post, juce::var kitManifest, SetPattern setPattern = {}, SampleHost samples = {}, RackHost rack = {}, LoudnessHost loudness = {});

        juce::StringArray toolNames() const override;
        void call (const juce::String& tool, const juce::var& args, std::function<void (openui::lang::ToolResult)> done) override;

    private:
        openui::lang::ToolResult listSamples (const juce::var& args) const;
        openui::lang::ToolResult triggerPad (const juce::var& args) const;
        openui::lang::ToolResult setPatternTool (const juce::var& args) const;
        void loadSampleTool (const juce::var& args, std::function<void (openui::lang::ToolResult)> done) const;
        openui::lang::ToolResult listModules (const juce::var& args) const;
        openui::lang::ToolResult listDevices (const juce::var& args) const;
        openui::lang::ToolResult listParameters (const juce::var& args) const;
        openui::lang::ToolResult addDevice (const juce::var& args) const;
        openui::lang::ToolResult setEffect (const juce::var& args) const;
        openui::lang::ToolResult moveDevice (const juce::var& args) const;
        openui::lang::ToolResult removeDevice (const juce::var& args) const;
        std::variant<RackDevice, juce::String> activeDevice (const juce::String& tool, const juce::var& args) const;
        openui::lang::ToolResult captureLoudness (const juce::var& args) const;
        void auditionTool (const juce::var& args, std::function<void (openui::lang::ToolResult)> done);

        std::function<bool (int, int)> post;
        juce::var manifest;
        SetPattern setPattern;
        SampleHost sampleHost;
        RackHost rackHost;
        LoudnessHost loudnessHost;

        /** What is auditioning, kept on the message thread (the engine's flag lags one audio block). Shared with the host's
            answer so that an answer landing after these tools are gone touches nothing of theirs. */
        struct Audition
        {
            juce::String name;
            double endsAtMs = 0.0;   // when the sound ends by itself; infinite until the host says how long it is
            int generation = 0;
        };
        std::shared_ptr<Audition> audition = std::make_shared<Audition>();
    };
}
