#pragma once

#include <openui_juce/openui_juce.h>

#include "SampleForm.h"

// The preview app's one window (design 6.13): a Panel, a speed slider, Restart, "Open .oui...",
// and a log of host events and diagnostics. It streams a program into the Panel from a timer.

namespace openui::preview
{
    class PreviewWindow final : public juce::Component,
                                private juce::Timer
    {
    public:
        static constexpr int defaultCharsPerSecond = 40, minCharsPerSecond = 5, maxCharsPerSecond = 400;

        /** Streams `program` at `charsPerSecond` as soon as the window exists. A test may pass a rate
            above the slider's range; the slider then shows its maximum. */
        explicit PreviewWindow (int charsPerSecond = defaultCharsPerSecond,
                                const juce::String& program = openui::sample::sampleFormProgram);
        ~PreviewWindow() override;

        /** A clean slate (Ruling 26): replaces the Panel with a new one (new runtime, store and
            reconciler), then streams the program from its first character. */
        void restart();

        /** Loads a program from a file and streams it from a clean slate. A file that is missing or
            empty is logged and leaves what is showing alone. */
        void openFile (const juce::File&);

        bool isStreamFinished() const  { return finished; }
        render::Panel& getPanel()      { return *panel; }
        juce::String getLogText() const  { return log.getText(); }

        void resized() override;

    private:
        void timerCallback() override;
        void chooseFile();
        void finishStream();
        void makePanel();
        void addLog (const juce::String& line);

        // Declared before `panel`: the Panel keeps references to both.
        render::ComponentRegistry registry;
        struct NoTools final : lang::ToolProvider
        {
            juce::StringArray toolNames() const override  { return {}; }   // so the Runtime reports tool-not-found
            void call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done) override;
        } tools;

        std::unique_ptr<render::Panel> panel;
        juce::Label speedLabel;
        juce::Slider speed;
        juce::TextButton restartButton { "Restart" }, openButton { "Open .oui..." };
        juce::TextEditor log;
        std::unique_ptr<juce::FileChooser> chooser;   // a member so it outlives launchAsync

        juce::String program;
        int position = 0, charsPerSecond;
        double owed = 0.0, lastTickMs = 0.0;   // fractional characters carried between ticks
        bool finished = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewWindow)
    };
}
