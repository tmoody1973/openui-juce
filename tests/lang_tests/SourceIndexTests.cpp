#include "RuntimeTestSupport.h"

using namespace openui::lang;
using namespace runtime_tests;

// Inline list elements carry their written position, so a renderer's addresses hold still
// while a forward reference arrives (design 6.4).
class SourceIndexTests final : public juce::UnitTest
{
public:
    SourceIndexTests() : juce::UnitTest ("Source index", "lang") {}

    static int indexOf (const juce::var& v)
    {
        const auto* c = asComponent (v);
        return c != nullptr ? c->sourceIndex : -99;
    }

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::String::fromUTF8 (openui::embedded::standardLibraryJson, openui::embedded::standardLibraryJsonSize)));
        expect (lib.has_value(), "the embedded library loads");

        if (! lib.has_value())
            return;

        beginTest ("an inline list item keeps its written index while a forward reference is pending, and after");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack([header, Input(\"a\")])\n");
            expectEquals (indexOf (rt.current().root["children"][0]), 1, "the Input is alone but still index 1");
            rt.push ("header = TextContent(\"h\")\n");
            rt.end();
            expectEquals ((int) rt.current().root["children"].size(), 2);
            expectEquals (indexOf (rt.current().root["children"][1]), 1);
            expectEquals (indexOf (rt.current().root["children"][0]), -1, "header is a named statement's shared value");
        }

        beginTest ("a list given through a statement is indexed too (evalArray)");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack(fields)\nfields = [Input(\"a\"), Input(\"b\")]\n");
            rt.end();
            expectEquals (indexOf (rt.current().root["children"][0]), 0);
            expectEquals (indexOf (rt.current().root["children"][1]), 1);
        }

        beginTest ("slotSourceIndex records each kept list item's written index (m3-rulings.md Ruling 9)");
        {
            const auto slotIndexes = [] (const juce::var& v)
            {
                juce::StringArray out;

                if (const auto* c = asComponent (v))
                    if (auto it = c->slotSourceIndex.find ("children"); it != c->slotSourceIndex.end())
                        for (auto i : it->second)
                            out.add (juce::String (i));

                return out.joinIntoString (",");
            };

            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack([header, rows])\nrows = [Input(\"a\"), Input(\"b\")]\n");
            expectEquals (slotIndexes (rt.current().root), juce::String ("1"), "rows alone, still written at 1");
            rt.push ("header = TextContent(\"h\")\n");
            rt.end();
            expectEquals (slotIndexes (rt.current().root), juce::String ("0,1"));
            expectEquals ((int) rt.current().root["children"][1].size(), 2, "rows kept as a nested list");
        }

        beginTest ("an array statement with a pending reference keeps written indexes");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack(fields)\nfields = [header, Input(\"a\")]\n");
            expectEquals (indexOf (rt.current().root["children"][0]), 1);
            rt.push ("header = TextContent(\"h\")\n");
            rt.end();
            expectEquals (indexOf (rt.current().root["children"][1]), 1);
        }

        beginTest ("a shared array element reached by index is copied, never retagged");
        {
            RecordingProvider tools;
            const auto program = juce::String ("root = Stack([Stack(a), Stack([a[1], Input(\"z\")])])\na = [Input(\"x\"), Input(\"y\")]\n");

            for (int run = 0; run < 2; ++run)
            {
                Runtime rt (*lib, {}, tools);
                rt.push (program);
                rt.end();
                const auto first = rt.current().root["children"][0]["children"];
                const auto second = rt.current().root["children"][1]["children"];
                expectEquals (indexOf (first[0]), 0, "a's own x");
                expectEquals (indexOf (first[1]), 1, "a's own y is not retagged by a[1]");
                expectEquals (indexOf (second[0]), 0, "the a[1] copy sits at 0 in its own list");
                expectEquals (indexOf (second[1]), 1, "z");
            }
        }

        beginTest ("@Each items keep -1");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack(@Each([1, 2], \"x\", Input(\"n\")))\n");
            rt.end();
            expectEquals ((int) rt.current().root["children"].size(), 2);
            expectEquals (indexOf (rt.current().root["children"][0]), -1);
            expectEquals (indexOf (rt.current().root["children"][1]), -1);
        }

        beginTest ("a named statement's shared component is never written to");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.push ("root = Stack([Input(\"z\"), inp])\ninp = Input(\"a\")\n");
            rt.end();
            expectEquals (indexOf (rt.current().root["children"][0]), 0);
            expectEquals (indexOf (rt.current().root["children"][1]), -1, "inp is shared, so it stays -1");
        }

        beginTest ("setFieldValue takes form, field, componentType, value like Store::setField");
        {
            RecordingProvider tools;
            std::vector<HostEvent> events;
            Runtime form (*lib, {}, tools);
            form.onEvent = [&] (const HostEvent& e) { events.push_back (e); };
            form.push (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("state/003-form-scope/input.oui").loadFileAsString());
            form.end();
            form.setFieldValue ("contact", "email", "input", "a@b.co");
            expectEquals (compact (form.store().formState ("contact")),
                          juce::String (R"({"contact":{"email":{"value":"a@b.co","componentType":"input"}}})"));
        }
    }
};

static SourceIndexTests sourceIndexTests;
