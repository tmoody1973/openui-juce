#include "GalleryWindow.h"

namespace openui::gallery
{
    namespace
    {
        constexpr int galleryTickMs = 25;
        constexpr int galleryBarHeight = 40, galleryLogHeight = 150, galleryGap = 8, galleryListWidth = 230, galleryRowHeight = 22;
    }

    namespace
    {
        juce::String themeButtonText (theme::Theme t)
        {
            return t == theme::Theme::light ? "Theme: Light" : t == theme::Theme::dark ? "Theme: Dark" : "Theme: High contrast";
        }
    }

    void GalleryWindow::NoTools::call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done)
    {
        // The Runtime checks toolNames() first, so this is only a backstop with the same code.
        done ({ false, {}, "tool-not-found", "Tool \"" + tool + "\" not found" });
    }

    GalleryWindow::GalleryWindow (int rate, const juce::String& text)
        : entries (componentSamples()), program (text), charsPerSecond (juce::jmax (1, rate))
    {
        for (auto& fixture : fixtureEntries())
            entries.push_back (std::move (fixture));

        render::registerStandardComponents (registry);

        speedLabel.setText ("Characters per second", juce::dontSendNotification);
        speedLabel.setLookAndFeel (&toolbarLook);
        speed.setLookAndFeel (&toolbarLook);
        speed.setSliderStyle (juce::Slider::LinearHorizontal);
        speed.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 24);
        speed.setRange (minCharsPerSecond, maxCharsPerSecond, 1);
        speed.setValue (charsPerSecond, juce::dontSendNotification);
        speed.onValueChange = [this] { charsPerSecond = (int) speed.getValue(); };

        themeButton.onClick = [this] { cycleTheme(); };
        themeButton.setButtonText (themeButtonText (currentTheme));
        swatchView.setViewedComponent (&sheet, false);
        swatchView.setScrollBarsShown (true, true);
        restartButton.onClick = [this] { restart(); };
        openButton.onClick = [this] { chooseFile(); };

        log.setMultiLine (true);
        log.setReadOnly (true);
        log.setScrollbarsShown (true);
        log.setCaretVisible (false);

        list.setRowHeight (galleryRowHeight);

        for (juce::Component* c : { (juce::Component*) &list, (juce::Component*) &speedLabel, (juce::Component*) &speed,
                                    (juce::Component*) &restartButton, (juce::Component*) &openButton, (juce::Component*) &themeButton,
                                    (juce::Component*) &log, (juce::Component*) &swatchView })
            addAndMakeVisible (*c);

        swatchView.setVisible (false);   // the Panel is what shows until "Theme swatches" is chosen

        setSize (1140, 700);
        restart();
    }

    GalleryWindow::~GalleryWindow()
    {
        stopTimer();                // before any member goes
        chooser.reset();

        if (panel != nullptr)
            panel->onEvent = nullptr;
    }

    void GalleryWindow::resized()
    {
        auto r = getLocalBounds().reduced (galleryGap);
        list.setBounds (r.removeFromLeft (galleryListWidth));
        r.removeFromLeft (galleryGap);
        auto bar = r.removeFromTop (galleryBarHeight);
        openButton.setBounds (bar.removeFromRight (110));
        bar.removeFromRight (galleryGap);
        themeButton.setBounds (bar.removeFromRight (150));
        bar.removeFromRight (galleryGap);
        restartButton.setBounds (bar.removeFromRight (80));
        bar.removeFromRight (galleryGap);
        speedLabel.setBounds (bar.removeFromLeft (150));
        speed.setBounds (bar);

        log.setBounds (r.removeFromBottom (galleryLogHeight));
        r.removeFromBottom (galleryGap);
        swatchView.setBounds (r);

        if (panel != nullptr)   // setSize() in the constructor lays out before the first Panel exists
            panel->setBounds (r);
    }

    void GalleryWindow::makePanel()
    {
        // m3-rulings.md Ruling 26: a new Panel is a new runtime, store and reconciler, so nothing typed or declared before survives.
        // Order: the timer is already stopped; silence and detach the old Panel, destroy it, then build and add the new one.
        // Nothing here touches the old Panel after reset(). restart() may run from a button click (not from the Panel's own
        // onEvent, which only logs), so no Panel callback is on the stack when it goes.
        if (panel != nullptr)
        {
            panel->onEvent = nullptr;
            removeChildComponent (panel.get());
            panel.reset();
        }

        panel = std::make_unique<render::Panel> (registry, lang::FunctionMap{}, tools);

        // onEvent must never delete this window: finishStream() and the timer touch members after the Panel calls out.
        panel->onEvent = [this] (const lang::HostEvent& e)
        {
            addLog ("event " + e.type + (e.humanFriendlyMessage.isEmpty() ? juce::String() : ": " + e.humanFriendlyMessage));
        };

        panel->setTheme (currentTheme);   // the theme belongs to the window: a new Panel (Ruling 26) opens on it
        swatchView.setVisible (false);
        addAndMakeVisible (*panel);
        resized();
    }

    void GalleryWindow::restart()
    {
        stopTimer();
        makePanel();

        position = 0;
        owed = 0.0;
        finished = false;
        lastTickMs = juce::Time::getMillisecondCounterHiRes();
        log.clear();
        addLog ("streaming " + juce::String (program.length()) + " characters at " + juce::String (charsPerSecond) + " per second");
        startTimer (galleryTickMs);
    }

    void GalleryWindow::openFile (const juce::File& file)
    {
        const auto text = file.existsAsFile() ? file.loadFileAsString() : juce::String();

        if (text.isEmpty())
        {
            addLog ("could not read " + file.getFullPathName());   // keep what is showing: no stream that would read as success
            return;
        }

        program = text;
        followUpEdit = {};
        restart();
        addLog ("opened " + file.getFullPathName());
    }

    void GalleryWindow::showEntry (int index)
    {
        if (index < 0 || index >= getNumEntries())
            return;

        const auto& entry = entries[(size_t) index];
        program = {};

        for (const auto& chunk : entry.chunks)   // chunks are streamed as characters at the speed slider's rate
            program << chunk;

        followUpEdit = entry.followUpEdit;
        restart();
        addLog ((entry.isFixture ? "fixture " : "sample ") + entry.title);
    }

    void GalleryWindow::cycleTheme()
    {
        currentTheme = currentTheme == theme::Theme::light ? theme::Theme::dark
                     : currentTheme == theme::Theme::dark  ? theme::Theme::highContrast : theme::Theme::light;
        themeButton.setButtonText (themeButtonText (currentTheme));
        panel->setTheme (currentTheme);   // no rebuild: the stream, the controls and their state carry on
        applyWindowGround();
        addLog ("theme " + theme::folderName (currentTheme));
    }

    // The window behind the gallery shows while it resizes, so it takes the theme's ground (final review M-2).
    void GalleryWindow::applyWindowGround()
    {
        if (auto* host = findParentComponentOfClass<juce::ResizableWindow>())
            host->setBackgroundColour (theme::tokensFor (currentTheme).ground);
    }

    void GalleryWindow::showSwatches()
    {
        stopTimer();
        finished = true;   // nothing is streaming under the sheet
        panel->setVisible (false);
        swatchView.setVisible (true);
        addLog ("theme swatches: " + juce::String (sheet.swatchCount()) + " swatches in three sets");
    }

    // Row 0 is "Theme swatches"; row r + 1 is entry r. The swatch sheet is a native view, so it is not a catalogue entry.
    int GalleryWindow::getNumRows()  { return getNumEntries() + 1; }

    void GalleryWindow::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (row < 0 || row > getNumEntries())
            return;

        const auto& laf = getLookAndFeel();

        if (selected)
            g.fillAll (laf.findColour (juce::TextEditor::highlightColourId));

        if (row == 0)
        {
            g.setColour (laf.findColour (juce::Label::textColourId));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Theme swatches", 6, 0, width - 12, height, juce::Justification::centredLeft, true);
            return;
        }

        const auto& entry = entries[(size_t) (row - 1)];

        g.setColour (laf.findColour (juce::Label::textColourId).withMultipliedAlpha (entry.isFixture ? 0.75f : 1.0f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ((entry.isFixture ? "fixture  " : "") + entry.title, 6, 0, width - 12, height, juce::Justification::centredLeft, true);
    }

    void GalleryWindow::selectedRowsChanged (int lastRowSelected)
    {
        if (lastRowSelected == 0)
            showSwatches();
        else
            showEntry (lastRowSelected - 1);   // -1 when the selection was cleared: nothing to show
    }

    void GalleryWindow::chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open an OpenUI Lang file", juce::File(), "*.oui");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (const auto file = fc.getResult(); file.existsAsFile())
                                      openFile (file);
                              });
    }

    void GalleryWindow::timerCallback()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        owed += charsPerSecond * (now - lastTickMs) / 1000.0;   // by elapsed time: timers run late
        lastTickMs = now;
        const auto count = (int) owed;
        owed -= count;

        if (count > 0)
        {
            const auto end = juce::jmin (program.length(), position + count);
            panel->push (program.substring (position, end));
            position = end;
        }

        if (position >= program.length())
            finishStream();
    }

    void GalleryWindow::finishStream()
    {
        stopTimer();
        panel->end();               // may call onEvent; it must not delete this window (members are used below)

        if (followUpEdit.isNotEmpty())
            panel->applyPatch (followUpEdit);

        panel->flushForTesting();   // intentional in production: the diagnostics below must be the final ones
        finished = true;

        const auto diagnostics = panel->diagnostics();
        addLog ("stream ended, " + juce::String ((int) diagnostics.size()) + " diagnostics");

        for (const auto& d : diagnostics)
            addLog ((d.warning ? "warning " : "error ") + d.source + "/" + d.code + ": " + d.message);
    }

    void GalleryWindow::addLog (const juce::String& line)
    {
        log.moveCaretToEnd();
        log.insertTextAtCaret (line + "\n");
    }
}
