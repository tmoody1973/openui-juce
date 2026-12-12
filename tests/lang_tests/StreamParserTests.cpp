#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class StreamParserTests final : public juce::UnitTest
{
public:
    StreamParserTests() : juce::UnitTest ("StreamParser", "lang") {}

    /** "name=<value s-expression>" per statement, joined by "; ". */
    static juce::String describe (const ProgramSnapshot& snap)
    {
        juce::StringArray parts;

        for (const auto* s : snap.statements)
            parts.add (s->name + "=" + s->value->toDebugString());

        return parts.joinIntoString ("; ");
    }

    static juce::String streamed (const juce::StringArray& chunks)
    {
        StreamParser p;

        for (const auto& c : chunks)
            p.push (c);

        p.end();
        return describe (p.snapshot());
    }

    static juce::String batch (const juce::String& text)
    {
        StreamParser p;
        p.push (text);
        p.end();
        return describe (p.snapshot());
    }

    void runTest() override
    {
        beginTest ("completed statements are parsed once (pointer stable across pushes)");
        StreamParser p;
        p.push ("a = 1\nb = ");
        auto first = p.snapshot();
        expect (first.statements.size() == 1, "pending b has no expression yet");
        const auto* a = first.statements[0];
        p.push ("2\nc = 3");
        auto second = p.snapshot();
        expect (second.statements.size() == 3);
        expect (second.statements[0] == a);
        expectEquals (describe (second), juce::String ("a=1; b=2; c=3"));

        beginTest ("rule 3: a pending statement that needed closing does not replace a completed one");
        StreamParser r;
        r.push ("t = Text(\"done\")\nt = Text(\"part");
        expectEquals (describe (r.snapshot()), juce::String ("t=(Text \"done\")"));
        r.end();
        expectEquals (describe (r.snapshot()), juce::String ("t=(Text \"part\")"), "at stream end a redefinition wins");

        beginTest ("rule 4: a late fence makes the parser start again");
        expectEquals (streamed ({ "Here you go:\n", "```openui\nroot = Stack([Text(\"a\")])\n", "```\nEnjoy." }),
                      juce::String ("root=(Stack [(Text \"a\")])"));
        expectEquals (streamed ({ "root = Stack([a])\na = Text(\"x\")\n", "Hmm\n```openui\nroot = Stack([b])\nb = Text(\"y\")\n```" }),
                      juce::String ("root=(Stack [b]); b=(Text \"y\")"), "the cached root is discarded");

        beginTest ("crlfSplitAcrossChunks");
        expectEquals (streamed ({ "a = 1\r", "\nb = Stack([\r", "\n  c])\r\n" }), batch ("a = 1\r\nb = Stack([\r\n  c])\r\n"));
        expectEquals (batch ("a = 1\r\nb = Stack([\r\n  c])\r\n"), juce::String ("a=1; b=(Stack [c])"));

        beginTest ("nonAsciiSplitAcrossChunks");
        expectEquals (streamed (juce::StringArray (juce::String ("t = Text(\"Caf"), juce::String::fromUTF8 ("\xc3\xa9 "),
                                                   juce::String::fromUTF8 ("\xf0\x9f\xa5\x81\")"))),
                      juce::String::fromUTF8 ("t=(Text \"Caf\xc3\xa9 \xf0\x9f\xa5\x81\")"));

        beginTest ("incomplete after the stream ends inside a string");
        StreamParser s;
        s.push ("root = Stack([t])\nt = Text(\"a");
        s.push ("\\");
        s.end();
        auto snap = s.snapshot();
        expect (snap.incomplete && snap.ended);
        expectEquals (describe (snap), juce::String ("root=(Stack [t]); t=(Text \"a\\\")"));

        beginTest ("apostrophe in prose before an unfenced program");
        expectEquals (batch ("Here's your page:\nroot = Stack([])\nt = 1"), juce::String ("root=(Stack []); t=1"));

        beginTest ("hasText distinguishes empty from prose-only");
        StreamParser e;
        e.push ("  \n");
        e.end();
        expect (! e.snapshot().hasText && e.snapshot().statements.empty());
        StreamParser prose;
        prose.push ("Sorry, I can't help.");
        prose.end();
        expect (prose.snapshot().hasText && prose.snapshot().statements.empty());
    }
};

static StreamParserTests streamParserTests;
