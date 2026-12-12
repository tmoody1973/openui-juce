#include <openui_juce/openui_juce.h>

#include <regex>

using namespace openui::lang;

namespace
{
    /** Statement names as the reference conformance runner reads them from merged text. */
    juce::StringArray namesIn (const juce::String& text)
    {
        static const std::regex statementName (R"(^(\$?\w+)\s*=(?!=))");
        juce::StringArray names;

        for (const auto& line : juce::StringArray::fromLines (text))
        {
            std::smatch m;
            const auto s = line.toStdString();

            if (std::regex_search (s, m, statementName))
                names.add (m[1].str());
        }

        return names;
    }

    juce::String mergeFixture (const char* name)
    {
        const auto dir = juce::File (OPENUI_FIXTURES_DIR).getChildFile ("editing").getChildFile (name);
        return mergeProgram (dir.getChildFile ("input.oui").loadFileAsString(), dir.getChildFile ("patch.oui").loadFileAsString());
    }

    std::set<juce::String> reachIn (const juce::String& text, const juce::String& entry)
    {
        StreamParser p;
        p.push (text);
        p.end();
        return reachableFrom (p.snapshot(), entry);
    }
}

class MergeTests final : public juce::UnitTest
{
public:
    MergeTests() : juce::UnitTest ("Merge", "lang") {}

    void runTest() override
    {
        beginTest ("the editing fixtures' statements");
        expectEquals (namesIn (mergeFixture ("001-replace-and-add")).joinIntoString (","), juce::String ("root,a,b,c"));
        expectEquals (namesIn (mergeFixture ("002-delete-and-gc")).joinIntoString (","), juce::String ("root,$x,a"));
        expectEquals (namesIn (mergeFixture ("003-state-delete")).joinIntoString (","), juce::String ("root,a"));
        expectEquals (namesIn (mergeFixture ("005-fenced-patch")).joinIntoString (","), juce::String ("root,a,b"));
        expectEquals (namesIn (mergeFixture ("006-no-root-statement-no-gc")).joinIntoString (","), juce::String ("page,a,x"));

        beginTest ("statements keep their original text");
        expectEquals (mergeFixture ("001-replace-and-add"),
                      juce::String ("root = Stack([a, b, c])\na = Text(\"A2\")\nb = Text(\"B\")\nc = Text(\"C\")"));

        beginTest ("a multi-line ternary in the patch replaces as one statement");
        expectEquals (mergeProgram ("root = Stack([t])\nt = Text(\"a\")", "t = $c\n  ? Text(\"x\")\n  : Text(\"y\")"),
                      juce::String ("root = Stack([t])\nt = $c\n  ? Text(\"x\")\n  : Text(\"y\")"));

        beginTest ("a statement read only by a query's arguments is kept");
        expectEquals (mergeProgram ("root = Stack([a])\na = Text(\"A\")\nf = \"open\"\nq = Query(\"list\", {status: f}, [])\nz = Text(\"Z\")",
                                    "a = Text(\"A2\")"),
                      juce::String ("root = Stack([a])\na = Text(\"A2\")\nf = \"open\"\nq = Query(\"list\", {status: f}, [])"));

        beginTest ("reachableFrom: the entry, what it reaches, and what state and queries reach");
        const auto reach = reachIn ("root = Stack([a, l])\na = Text(\"A\")\nz = Text(\"Z\")\nf = 1\nq = Query(\"t\", {v: f}, [])\n"
                                    "$s = g\ng = 2\nl = @Each([1], \"z\", z)", "root");
        juce::StringArray reached;

        for (const auto& n : reach)
            reached.add (n);

        expectEquals (reached.joinIntoString (","), juce::String ("$s,a,f,g,l,q,root"));

        beginTest ("mergeProvisional: a half-written statement never replaces a finished one, and nothing is removed");
        const juce::String current ("root = Stack([a, b])\na = Text(\"A\")\nb = Text(\"B\")\nc = Text(\"C\")");
        expectEquals (mergeProvisional (current, "root = Stack([a])\nb = nu"),
                      juce::String ("root = Stack([a])\na = Text(\"A\")\nb = Text(\"B\")\nc = Text(\"C\")"));
        expectEquals (mergeProvisional (current, "b = null\nd = Te"),
                      juce::String ("root = Stack([a, b])\na = Text(\"A\")\nb = Text(\"B\")\nc = Text(\"C\")\nd = Te"));

        beginTest ("review: a patch statement the parser rejects leaves the existing statement untouched");
        expectEquals (mergeProgram ("root = Stack([a])\na = Text(\"A\")", "root ="),
                      juce::String ("root = Stack([a])\na = Text(\"A\")"));
        const auto tooDeep = "a = " + juce::String::repeatedString ("[", maxNestingDepth + 1) + "1"
                           + juce::String::repeatedString ("]", maxNestingDepth + 1);
        expectEquals (mergeProgram ("root = Stack([a])\na = Text(\"A\")", tooDeep),
                      juce::String ("root = Stack([a])\na = Text(\"A\")"));
        expectEquals (mergeProvisional ("root = Stack([a])\na = Text(\"A\")", "root =\na = Text(\"B\")\nz"),
                      juce::String ("root = Stack([a])\na = Text(\"B\")"));

        beginTest ("review: an unparsable root in the current program does not delete everything");
        expectEquals (mergeProgram ("root =\npage = Stack([a])\na = Text(\"A\")\nb = Text(\"B\")", "b = Text(\"B2\")"),
                      juce::String ("page = Stack([a])\na = Text(\"A\")\nb = Text(\"B2\")"));

        beginTest ("mergeProvisional: editing/001's patch a character at a time keeps every original statement");
        const auto dir = juce::File (OPENUI_FIXTURES_DIR).getChildFile ("editing/001-replace-and-add");
        const auto input = dir.getChildFile ("input.oui").loadFileAsString();
        const auto patch = dir.getChildFile ("patch.oui").loadFileAsString();
        const auto original = namesIn (input);

        for (int i = 0; i <= patch.length(); ++i)
        {
            const auto names = namesIn (mergeProvisional (input, patch.substring (0, i)));

            for (const auto& name : original)
                expect (names.contains (name), name + " lost after " + juce::String (i) + " characters");
        }

        expectEquals (namesIn (mergeProvisional (input, patch)).joinIntoString (","), juce::String ("root,a,b,c"));
    }
};

static MergeTests mergeTests;
