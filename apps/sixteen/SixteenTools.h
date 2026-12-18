#pragma once

#include <openui_juce/openui_juce.h>

#include <array>
#include <functional>

namespace sixteen
{
    /** Sixteen's tools for generated panels (R7), with exactly the inputs sixteenToolDescriptors() teaches:
        `list_samples {}` answers `[{ name, seconds, tempo, key }]` for every manifest file (null where the manifest has none);
        `trigger_pad { pad: 1-16, velocity: 1-127 = 100 }` posts the note-on, then the note-off at once, and answers
        `{ pad, velocity }`; `set_pattern { pad: 1-16, steps: 16 numbers 0-127, 0 = off }` (true and false read as 100 and 0)
        hands the pad's sixteen steps to `setPattern` and answers `{ pad, steps: <count on> }`. Bad input answers `{ ok = false, code "tool-error", message }`. Runs on the Runtime's thread (the
        message thread); `post` is the engine's lock-free note inbox (Engine::postNote) and returns false when it refused. */
    class SixteenTools final : public openui::lang::ToolProvider
    {
    public:
        /** `pad` is 1 to 16; `setPattern` returns false when it refused (a null one refuses every call). */
        using SetPattern = std::function<bool (int pad, const std::array<int, 16>& velocities)>;

        SixteenTools (std::function<bool (int note, int velocity)> post, juce::var kitManifest, SetPattern setPattern = {});

        juce::StringArray toolNames() const override;
        void call (const juce::String& tool, const juce::var& args, std::function<void (openui::lang::ToolResult)> done) override;

    private:
        openui::lang::ToolResult listSamples (const juce::var& args) const;
        openui::lang::ToolResult triggerPad (const juce::var& args) const;
        openui::lang::ToolResult setPatternTool (const juce::var& args) const;

        std::function<bool (int, int)> post;
        juce::var manifest;
        SetPattern setPattern;
    };
}
