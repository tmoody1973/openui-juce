// Hello OpenUI: streams a recorded OpenUI Lang reply into a native JUCE panel. Offline: no key, no network. See README.md.
#include <openui_juce/openui_juce.h>
#include <HelloOpenUIData.h>   // hello.openui.txt, embedded by CMake
#include "Gauge.h"

using namespace openui;

namespace
{
    // The host's tools, which `Query` and `Mutation` call. This reply calls none.
    struct NoTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }
        void call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            done ({ false, {}, "tool-not-found", "No tool named " + tool });
        }
    };

    render::ComponentRegistry makeRegistry()
    {
        render::ComponentRegistry registry;
        render::registerStandardComponents (registry);   // the OpenUI standard library
        hello::registerGauge (registry);                 // and one component of our own
        return registry;
    }

    class HelloPanel final : public juce::Component
    {
    public:
        HelloPanel()
        {
            addAndMakeVisible (panel);
            const auto reply = transport::parseStoredMessage (juce::String::fromUTF8 (HelloOpenUIData::hello_openui_txt,
                                                                                       HelloOpenUIData::hello_openui_txtSize));
            replay.play (reply.content, 90.0);   // characters per second: slow enough to watch the panel build
            setSize (460, 460);
        }

        void resized() override  { panel.setBounds (getLocalBounds().reduced (16)); }

    private:
        render::ComponentRegistry registry = makeRegistry();   // filled before the Panel, which reads it once
        NoTools tools;
        render::Panel panel { registry, {}, tools };
        render::ReplayPlayer replay { [this] (const juce::String& text) { panel.push (text); }, [this] { panel.end(); } };
    };

    struct HelloWindow final : juce::DocumentWindow
    {
        HelloWindow() : DocumentWindow ("Hello OpenUI", theme::tokensFor (theme::Theme::light).ground, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new HelloPanel(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override  { juce::JUCEApplication::quit(); }
    };

    struct HelloApp final : juce::JUCEApplication
    {
        const juce::String getApplicationName() override     { return "Hello OpenUI"; }
        const juce::String getApplicationVersion() override  { return "0.1.0"; }
        void initialise (const juce::String&) override        { window = std::make_unique<HelloWindow>(); }
        void shutdown() override                              { window.reset(); }

        std::unique_ptr<HelloWindow> window;
    };
}

START_JUCE_APPLICATION (HelloApp)
