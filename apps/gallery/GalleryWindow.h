#pragma once

#include <openui_juce/openui_juce.h>

#include "GalleryCatalog.h"
#include "SwatchSheet.h"

// The gallery app's one window (design 6.6, 6.13): a list down the left of every component sample and every
// conformance fixture, and beside it a Panel, a speed slider, Restart, "Open .oui...", and a log of host events
// and diagnostics. Choosing an entry streams it into a fresh Panel from a timer, then applies its follow-up edit.
// A theme button cycles Light, Dark and High contrast; the theme belongs to the window, so a new Panel opens on it. The
// first list row, "Theme swatches", shows the SwatchSheet in place of the Panel.

namespace openui::gallery
{
    class GalleryWindow final : public juce::Component,
                                private juce::ListBoxModel,
                                private juce::Timer
    {
    public:
        static constexpr int defaultCharsPerSecond = 40, minCharsPerSecond = 5, maxCharsPerSecond = 400;

        /** Streams `program` at `charsPerSecond` as soon as the window exists. A test may pass a rate
            above the slider's range; the slider then shows its maximum. */
        explicit GalleryWindow (int charsPerSecond = defaultCharsPerSecond,
                                const juce::String& program = sampleFormProgram());
        ~GalleryWindow() override;

        /** A clean slate (m3-rulings.md Ruling 26): replaces the Panel with a new one (new runtime, store and
            reconciler), then streams the program from its first character. */
        void restart();

        /** Streams entry `index` of the list (samples first, then fixtures) from a clean slate, then its follow-up
            edit when it has one. An index outside the list does nothing. */
        void showEntry (int index);

        int getNumEntries() const  { return (int) entries.size(); }
        const GalleryEntry& getEntry (int index) const  { return entries[(size_t) index]; }

        /** Loads a program from a file and streams it from a clean slate. A file that is missing or
            empty is logged and leaves what is showing alone. */
        void openFile (const juce::File&);

        /** The toolbar button that cycles Light, Dark, High contrast and back, and sets the Panel's theme. */
        juce::TextButton& getThemeButton()  { return themeButton; }
        theme::Theme galleryTheme() const   { return currentTheme; }

        /** Shows the swatch sheet (all three token sets side by side) in place of the Panel, with no stream running. The
            next entry, Restart or Open brings the Panel back. */
        void showSwatches();
        bool isShowingSwatches() const      { return swatchView.isVisible(); }
        SwatchSheet& getSwatchSheet()       { return sheet; }

        bool isStreamFinished() const  { return finished; }
        render::Panel& getPanel()      { return *panel; }
        juce::String getLogText() const  { return log.getText(); }

        void resized() override;
        void parentHierarchyChanged() override  { applyWindowGround(); }

    private:
        void cycleTheme();
        void applyWindowGround();
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;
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
        // The toolbar sits on the window's light ground, so its text takes a light scheme (the stock
        // LookAndFeel_V4 light one; the gallery's theme switch comes later in M5); the list, buttons and log keep the default dark look, on their own
        // dark fills. Declared before the controls that use it, so it outlives them.
        juce::LookAndFeel_V4 toolbarLook { juce::LookAndFeel_V4::getLightColourScheme() };
        juce::Label speedLabel;
        juce::Slider speed;
        juce::TextButton restartButton { "Restart" }, openButton { "Open .oui..." }, themeButton;
        juce::TextEditor log;
        SwatchSheet sheet;
        juce::Viewport swatchView;
        theme::Theme currentTheme = theme::Theme::light;
        std::vector<GalleryEntry> entries;
        juce::ListBox list { "entries", this };
        std::unique_ptr<juce::FileChooser> chooser;   // a member so it outlives launchAsync

        juce::String program, followUpEdit;   // the stream, and the patch applied after it ends ("" when none)
        int position = 0, charsPerSecond;
        double owed = 0.0, lastTickMs = 0.0;   // fractional characters carried between ticks
        bool finished = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GalleryWindow)
    };
}
