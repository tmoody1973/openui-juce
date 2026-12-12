#include "PreviewWindow.h"

namespace openui::preview
{
    namespace
    {
        constexpr int previewTickMs = 25;
        constexpr int previewBarHeight = 40, previewLogHeight = 150, previewGap = 8;
    }

    void PreviewWindow::NoTools::call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done)
    {
        // The Runtime checks toolNames() first, so this is only a backstop with the same code.
        done ({ false, {}, "tool-not-found", "Tool \"" + tool + "\" not found" });
    }

    PreviewWindow::PreviewWindow (int rate, const juce::String& text)
        : program (text), charsPerSecond (juce::jmax (1, rate))
    {
        render::registerStandardComponents (registry);

        speedLabel.setText ("Characters per second", juce::dontSendNotification);
        speed.setSliderStyle (juce::Slider::LinearHorizontal);
        speed.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 24);
        speed.setRange (minCharsPerSecond, maxCharsPerSecond, 1);
        speed.setValue (charsPerSecond, juce::dontSendNotification);
        speed.onValueChange = [this] { charsPerSecond = (int) speed.getValue(); };

        restartButton.onClick = [this] { restart(); };
        openButton.onClick = [this] { chooseFile(); };

        log.setMultiLine (true);
        log.setReadOnly (true);
        log.setScrollbarsShown (true);
        log.setCaretVisible (false);

        for (juce::Component* c : { (juce::Component*) &speedLabel, (juce::Component*) &speed,
                                    (juce::Component*) &restartButton, (juce::Component*) &openButton, (juce::Component*) &log })
            addAndMakeVisible (*c);

        setSize (900, 700);
        restart();
    }

    PreviewWindow::~PreviewWindow()
    {
        stopTimer();                // before any member goes
        chooser.reset();

        if (panel != nullptr)
            panel->onEvent = nullptr;
    }

    void PreviewWindow::resized()
    {
        auto r = getLocalBounds().reduced (previewGap);
        auto bar = r.removeFromTop (previewBarHeight);
        openButton.setBounds (bar.removeFromRight (110));
        bar.removeFromRight (previewGap);
        restartButton.setBounds (bar.removeFromRight (80));
        bar.removeFromRight (previewGap);
        speedLabel.setBounds (bar.removeFromLeft (150));
        speed.setBounds (bar);

        log.setBounds (r.removeFromBottom (previewLogHeight));
        r.removeFromBottom (previewGap);
        if (panel != nullptr)   // setSize() in the constructor lays out before the first Panel exists
            panel->setBounds (r);
    }

    void PreviewWindow::makePanel()
    {
        // Ruling 26: a new Panel is a new runtime, store and reconciler, so nothing typed or declared before survives.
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

        addAndMakeVisible (*panel);
        resized();
    }

    void PreviewWindow::restart()
    {
        stopTimer();
        makePanel();

        position = 0;
        owed = 0.0;
        finished = false;
        lastTickMs = juce::Time::getMillisecondCounterHiRes();
        log.clear();
        addLog ("streaming " + juce::String (program.length()) + " characters at " + juce::String (charsPerSecond) + " per second");
        startTimer (previewTickMs);
    }

    void PreviewWindow::openFile (const juce::File& file)
    {
        const auto text = file.existsAsFile() ? file.loadFileAsString() : juce::String();

        if (text.isEmpty())
        {
            addLog ("could not read " + file.getFullPathName());   // keep what is showing: no stream that would read as success
            return;
        }

        program = text;
        restart();
        addLog ("opened " + file.getFullPathName());
    }

    void PreviewWindow::chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open an OpenUI Lang file", juce::File(), "*.oui");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (const auto file = fc.getResult(); file.existsAsFile())
                                      openFile (file);
                              });
    }

    void PreviewWindow::timerCallback()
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

    void PreviewWindow::finishStream()
    {
        stopTimer();
        panel->end();               // may call onEvent; it must not delete this window (members are used below)
        panel->flushForTesting();   // intentional in production: the diagnostics below must be the final ones
        finished = true;

        const auto diagnostics = panel->diagnostics();
        addLog ("stream ended, " + juce::String ((int) diagnostics.size()) + " diagnostics");

        for (const auto& d : diagnostics)
            addLog ((d.warning ? "warning " : "error ") + d.source + "/" + d.code + ": " + d.message);
    }

    void PreviewWindow::addLog (const juce::String& line)
    {
        log.moveCaretToEnd();
        log.insertTextAtCaret (line + "\n");
    }
}
