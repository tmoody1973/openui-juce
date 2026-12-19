#include <openui_juce/openui_juce.h>
#include <HelloOpenUIData.h>
#include "../../examples/hello-openui/Gauge.h"

#include <set>

// examples/hello-openui through the calls its Main.cpp makes (registry, Panel, parseStoredMessage, ReplayPlayer), headless:
// the panel is never shown. Also checks that docs/custom-components.md quotes Gauge.h as it is compiled here.
class HelloOpenUITests final : public juce::UnitTest
{
public:
    HelloOpenUITests() : juce::UnitTest ("Hello OpenUI example", "examples") {}

    struct NoTools final : openui::lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }
        void call (const juce::String&, const juce::var&, std::function<void (openui::lang::ToolResult)> done) override
        {
            done ({ false, {}, "tool-not-found", "no tools" });
        }
    };

    static openui::render::ComponentRegistry makeRegistry()
    {
        openui::render::ComponentRegistry registry;
        openui::render::registerStandardComponents (registry);
        hello::registerGauge (registry);
        return registry;
    }

    static void pump (int ms)  { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void runTest() override
    {
        using namespace openui;

        const auto registry = makeRegistry();

        beginTest ("Gauge is in the exported library spec");
        {
            const auto spec = registry.librarySpec();
            expectEquals (spec["components"]["Gauge"]["signature"].toString(),
                          juce::String ("Gauge(value: number, max: number, label?: string)"));
            expect (spec["schema"]["$defs"].hasProperty ("Gauge"));
        }

        beginTest ("the recording streams into the expected panel");
        {
            NoTools tools;
            render::Panel panel { registry, {}, tools };
            panel.setSize (460, 460);

            const auto reply = transport::parseStoredMessage (juce::String::fromUTF8 (HelloOpenUIData::hello_openui_txt,
                                                                                       HelloOpenUIData::hello_openui_txtSize));
            expect (reply.ended, "the recording has its end line");

            // The panel grows statement by statement, not all at once: fed one line at a time, as a stream delivers it, with
            // no timer involved (a late tick on a slow runner could hand ReplayPlayer's whole recording over in one chunk).
            {
                render::Panel stepped { registry, {}, tools };
                stepped.setSize (460, 460);
                std::set<int> sizesSeen;

                for (const auto& line : juce::StringArray::fromLines (reply.content))
                {
                    stepped.push (line + "\n");
                    stepped.flushForTesting();
                    sizesSeen.insert (stepped.reconciler().addresses().size());
                }

                expect (sizesSeen.size() >= 3, "built in steps: " + juce::String ((int) sizesSeen.size()) + " distinct sizes");
            }

            bool done = false;
            render::ReplayPlayer replay { [&] (const juce::String& text) { panel.push (text); }, [&] { panel.end(); done = true; } };
            replay.play (reply.content, 3000.0);
            const auto deadline = juce::Time::getMillisecondCounterHiRes() + 10000.0;

            while (! done && juce::Time::getMillisecondCounterHiRes() < deadline)
                pump (5);

            expect (done, "the replay finished");
            panel.flushForTesting();

            for (const auto& d : panel.diagnostics())
                expect (false, "diagnostic: " + d.code + " " + d.message);

            const std::pair<const char*, const char*> expected[] {
                { "root", "Stack" }, { "card", "Card" }, { "header", "CardHeader" }, { "body", "Stack" }, { "volume", "Slider" },
                { "readout", "TextContent" }, { "gauge", "Gauge" }, { "buttons", "Buttons" }, { "reset", "Button" } };

            for (const auto& [statement, type] : expected)
                expectEquals (panel.reconciler().typeOf (statement), juce::String (type), statement);

            auto* gauge = dynamic_cast<hello::Gauge*> (panel.reconciler().find ("gauge"));
            expect (gauge != nullptr, "gauge is a hello::Gauge");

            if (gauge != nullptr)
            {
                expectWithinAbsoluteError (gauge->fraction, 0.4, 1.0e-9);
                expectEquals (gauge->label, juce::String ("Volume"));

                panel.setState ("$volume", juce::Array<juce::var> { 75 });   // what dragging the slider writes
                panel.flushForTesting();
                expect (dynamic_cast<hello::Gauge*> (panel.reconciler().find ("gauge")) == gauge, "the same Gauge, updated in place");
                expectWithinAbsoluteError (gauge->fraction, 0.75, 1.0e-9);
            }
        }

        beginTest ("docs/custom-components.md quotes Gauge.h");
        {
            const juce::File root (OPENUI_REPO_ROOT);
            const auto header = root.getChildFile ("examples/hello-openui/Gauge.h").loadFileAsString();
            const auto doc = root.getChildFile ("docs/custom-components.md").loadFileAsString();
            const auto body = header.fromFirstOccurrenceOf ("namespace hello", true, false).trimEnd();
            expect (body.isNotEmpty() && doc.contains (body), "the page's Gauge code differs from examples/hello-openui/Gauge.h");
        }
    }
};

static HelloOpenUITests helloOpenUITests;
