#include "GalleryWindow.h"

namespace
{
    class GalleryDocumentWindow final : public juce::DocumentWindow
    {
    public:
        GalleryDocumentWindow()
            : DocumentWindow ("OpenUI Gallery", openui::theme::tokensFor (openui::theme::Theme::light).ground, DocumentWindow::allButtons)   // the gallery opens on light and keeps this in step
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new openui::gallery::GalleryWindow(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override  { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    class GalleryApp final : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override     { return JUCE_APPLICATION_NAME_STRING; }
        const juce::String getApplicationVersion() override  { return JUCE_APPLICATION_VERSION_STRING; }

        void initialise (const juce::String&) override  { window = std::make_unique<GalleryDocumentWindow>(); }
        void shutdown() override                        { window.reset(); }

    private:
        std::unique_ptr<GalleryDocumentWindow> window;
    };
}

START_JUCE_APPLICATION (GalleryApp)
