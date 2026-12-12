#include "PreviewWindow.h"

namespace
{
    class PreviewDocumentWindow final : public juce::DocumentWindow
    {
    public:
        PreviewDocumentWindow()
            : DocumentWindow ("OpenUI Preview", juce::Colours::lightgrey, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new openui::preview::PreviewWindow(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override  { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    class PreviewApp final : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override     { return JUCE_APPLICATION_NAME_STRING; }
        const juce::String getApplicationVersion() override  { return JUCE_APPLICATION_VERSION_STRING; }

        void initialise (const juce::String&) override  { window = std::make_unique<PreviewDocumentWindow>(); }
        void shutdown() override                        { window.reset(); }

    private:
        std::unique_ptr<PreviewDocumentWindow> window;
    };
}

START_JUCE_APPLICATION (PreviewApp)
