#pragma once

#include "SampleHost.h"

#include <openui_juce/openui_juce.h>

#include <array>
#include <functional>

namespace sixteen
{
    /** Sixteen's tools for generated panels (R7), with exactly the inputs sixteenToolDescriptors() teaches:
        `list_samples {}` answers `[{ name, seconds, tempo, key }]` for every manifest file (null where the manifest has none);
        `trigger_pad { pad: 1-16, velocity: 1-127 = 100 }` posts the note-on, then the note-off at once, and answers
        `{ pad, velocity }`; `set_pattern { pad: 1-16, steps: 16 numbers 0-127, 0 = off }` (true and false read as 100 and 0)
        hands the pad's sixteen steps to `setPattern` and answers `{ pad, steps: <count on> }`;
        `load_sample { pad: 1-16, name }` loads library sample `name` onto the pad through the host's loader thread and answers
        later, on the message thread, `{ pad, name, seconds }`; a refusal (an unknown name, a bad pad, the 26 s limit) carries
        `neededSeconds` and `remainingSeconds` (always max (0, 26 - used)) in its data and its numbers in its message. Bad input answers `{ ok = false, code "tool-error", message }`. Runs on the Runtime's thread (the
        message thread); `post` is the engine's lock-free note inbox (Engine::postNote) and returns false when it refused. */
    class SixteenTools final : public openui::lang::ToolProvider
    {
    public:
        /** `pad` is 1 to 16; `setPattern` returns false when it refused (a null one refuses every call). */
        using SetPattern = std::function<bool (int pad, const std::array<int, 16>& velocities)>;

        SixteenTools (std::function<bool (int note, int velocity)> post, juce::var kitManifest, SetPattern setPattern = {}, SampleHost samples = {});

        juce::StringArray toolNames() const override;
        void call (const juce::String& tool, const juce::var& args, std::function<void (openui::lang::ToolResult)> done) override;

    private:
        openui::lang::ToolResult listSamples (const juce::var& args) const;
        openui::lang::ToolResult triggerPad (const juce::var& args) const;
        openui::lang::ToolResult setPatternTool (const juce::var& args) const;
        void loadSampleTool (const juce::var& args, std::function<void (openui::lang::ToolResult)> done) const;

        std::function<bool (int, int)> post;
        juce::var manifest;
        SetPattern setPattern;
        SampleHost sampleHost;
    };
}
