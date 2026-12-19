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
        beginTest ("review 8: CRLF inside a multi-line string keeps the \\r");
        // Pinned on purpose: the spec is silent and the reference lexer keeps the \r too, so a change must be deliberate.
        expectEquals (json (toCanonical (evaluateText ("root = Stack([Text(\"a\r\nb\")])"))["root"]), json (toCanonical (evaluateText ("root = Stack([Text(\"a\\r\\nb\")])"))["root"]));

        beginTest ("review 11: the 256-deep reference cap reports runtime-error on the statement that hit it");
        {
            juce::String chain = "root = s0\n";

            for (int i = 0; i < 300; ++i)
                chain << "s" << i << " = " << (i < 299 ? "s" + juce::String (i + 1) : juce::String ("Text(\"end\")")) << "\n";

            const auto result = evaluateText (chain);
            int hits = 0;

            for (const auto& d : result.errors)
                if (d.code == "runtime-error")
                {
                    ++hits;
                    expect (d.statementId.startsWith ("s"), "diagnostic names statement: " + d.statementId);
                    expectEquals (d.message, juce::String ("reference chain too deep"));
                }

            expectEquals (hits, 1);
        }

        beginTest ("spec 8.3: errors carry a message, and a hint (signature, or the available names)");
        {
            const auto find = [] (const Evaluated& e, const juce::String& code)
            {
                for (const auto& d : e.errors)
                    if (d.code == code)
                        return d;

                return Diagnostic{};
            };

            const auto missing = find (evaluateText ("root = Card()"), "missing-required");
            expectEquals (missing.message, juce::String ("missing required field \"/title\""));
            expectEquals (missing.hint, juce::String ("Signature: Card(title*, children). * marks required"));

            const auto unknown = find (evaluateText ("root = Stack([Nope(1)])"), "unknown-component");
            expect (unknown.message.contains ("Nope"), unknown.message);
            expectEquals (unknown.hint, juce::String ("Available components: Card, Stack, Text"));

            // Message wording follows the reference's validationMessage (lang-core parser/validation.ts @ d347e54).
            const auto fn = find (evaluateText ("root = Stack([Text(@Nope(1))])"), "unknown-function");
            expectEquals (fn.message, juce::String ("Unknown function \"@Nope\": not a built-in or action step. The call evaluates to null"));
            expect (fn.hint.startsWith ("Available functions: Count, First,"), fn.hint);
            expect (fn.hint.contains ("Round") && fn.hint.contains ("Set") && fn.hint.contains ("ToAssistant"), fn.hint);
        }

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
        const auto took = "2000 pushes took " + juce::String (elapsed, 0) + " ms";

        // The wall-clock bound runs locally and on macOS CI; the shared Linux and Windows runners set
        // OPENUI_SKIP_WALL_CLOCK=1 (owner's ruling, December 19, 2026) and only log the time.
        if (juce::SystemStats::getEnvironmentVariable ("OPENUI_SKIP_WALL_CLOCK", {}) == "1")
            logMessage (took + " (wall-clock bound skipped on this runner)");
        else
            expect (elapsed < 2000.0, took);

        beginTest ("review 6: a root that is a reference serializes as root");
        const auto evaluated = evaluateText ("root = page\npage = Card(\"x\", [])");
        const auto text6 = serializeProgram (evaluated, testLibrary());
        expect (text6.startsWith ("root = "), text6);
        expectEquals (json (toCanonical (evaluateText (text6))["root"]), json (toCanonical (evaluated)["root"]));
    }
};

static HardeningTests hardeningTests;
