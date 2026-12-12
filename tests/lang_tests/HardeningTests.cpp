// Regression tests for the Milestone 1 review findings (ledger: "Final:" lines).

#include <openui_juce/openui_juce.h>

#include <clocale>

using namespace openui::lang;

namespace
{
    Library testLibrary()
    {
        return *Library::fromJson (juce::JSON::parse (R"json({
          "root": "Stack",
          "schema": {
            "properties": { "Stack": {}, "Card": {}, "Text": {} },
            "$defs": {
              "Stack": { "properties": { "children": {}, "direction": {} }, "required": ["children"] },
              "Card":  { "properties": { "title": {}, "children": {} }, "required": ["title"] },
              "Text":  { "properties": { "text": {} }, "required": ["text"] }
            }
          }
        })json"));
    }

    Evaluated evaluateText (const juce::String& text)
    {
        StreamParser p;
        p.push (text);
        p.end();
        return evaluate (p.snapshot(), testLibrary(), {});
    }

    juce::String json (const juce::var& v)
    {
        return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
    }

    juce::String repeat (const juce::String& s, int n)
    {
        juce::String out;
        out.preallocateBytes ((size_t) (s.getNumBytesAsUTF8() * (size_t) n + 1));

        for (int i = 0; i < n; ++i)
            out << s;

        return out;
    }
}

class HardeningTests final : public juce::UnitTest
{
public:
    HardeningTests() : juce::UnitTest ("Hardening", "lang") {}

    void runTest() override
    {
        beginTest ("review 1: a # inside a string on a ternary continuation line is not a comment");
        expectEquals (prepareSource ("x = $c ?\n  \"#fff\" : \"#000\""), juce::String ("x = $c ?\n  \"#fff\" : \"#000\""));
        expectEquals (prepareSource ("x = $c ? \"a\"\n  // note\n: \"#0\""), juce::String ("x = $c ? \"a\"\n\n: \"#0\""));

        beginTest ("review 2a: a statement read by a state default is evaluated again when rendered");
        auto r = toCanonical (evaluateText ("$a = b\nb = $c\n$c = \"five\"\nroot = Stack([Text(b)])"));
        expectEquals (json (r["root"]), juce::String (R"({"type":"Stack","props":{"children":[{"type":"Text","props":{"text":"five"}}]}})"));
        expectEquals (r["errors"].size(), 0, json (r["errors"]));

        beginTest ("review 2b: each reference to a cyclic statement is evaluated separately (spec 2.3)");
        r = toCanonical (evaluateText ("root = Stack([b, a])\na = Card(\"A\", [b])\nb = Card(\"B\", [a])"));
        expectEquals (json (r["root"]["props"]["children"][1]),
                      juce::String (R"({"type":"Card","props":{"title":"A","children":[{"type":"Card","props":{"title":"B","children":[]}}]}})"));
        expectEquals (json (r["unresolved"]), juce::String (R"(["a","b"])"));

        beginTest ("review 3: long operator, member and reference chains do not overflow the stack");
        r = toCanonical (evaluateText ("root = Stack([Text(\"x\"" + repeat (" + 1", 100000) + ")])"));
        expect (r.isObject());
        r = toCanonical (evaluateText ("o = {}\nroot = Stack([Text(\"\" + o" + repeat (".a", 100000) + ")])"));
        expect (r.isObject());

        juce::String chain;

        for (int i = 0; i < 250; ++i)
            chain << "s" << i << " = " << repeat ("Stack([", 120) << "s" << (i + 1) << repeat ("])", 120) << "\n";

        r = toCanonical (evaluateText ("root = Stack([s0])\n" + chain + "s250 = Text(\"end\")"));
        expect (r.isObject());
        expect (json (r["errors"]).contains ("runtime-error"), json (r["errors"]));

        beginTest ("review 4: numbers parse and print the same under a comma-decimal locale");
        const juce::String saved (std::setlocale (LC_ALL, nullptr));
        const bool switched = std::setlocale (LC_ALL, "de_DE.UTF-8") != nullptr;
        expect (switched, "de_DE.UTF-8 locale missing: this test proves nothing");
        r = toCanonical (evaluateText ("root = Stack([Text(\"\" + 1.5 + \"|\" + (0.1 + 0.2) + \"|\" + \" 2.5 \" * 2)])"));
        const auto text = r["root"]["props"]["children"][0]["props"]["text"].toString();
        std::setlocale (LC_ALL, saved.toRawUTF8());
        expectEquals (text, juce::String ("1.5|0.30000000000000004|5"));

        beginTest ("review 5: an over-deep pending statement streamed a character at a time stays cheap");
        StreamParser p;
        const auto start = juce::Time::getMillisecondCounterHiRes();

        for (int i = 0; i < 2000; ++i)
        {
            p.push (i == 0 ? "x = " : "[");
            juce::ignoreUnused (p.snapshot());
        }

        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
        expect (elapsed < 2000.0, "2000 pushes took " + juce::String (elapsed, 0) + " ms");

        beginTest ("review 6: a root that is a reference serializes as root");
        const auto evaluated = evaluateText ("root = page\npage = Card(\"x\", [])");
        const auto text6 = serializeProgram (evaluated, testLibrary());
        expect (text6.startsWith ("root = "), text6);
        expectEquals (json (toCanonical (evaluateText (text6))["root"]), json (toCanonical (evaluated)["root"]));
    }
};

static HardeningTests hardeningTests;
