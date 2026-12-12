#include <openui_juce/openui_juce.h>

using openui::lang::prepareSource;

class PrepareTests final : public juce::UnitTest
{
public:
    PrepareTests() : juce::UnitTest ("Prepare", "lang") {}

    void check (const juce::String& input, const juce::String& expected)
    {
        expectEquals (prepareSource (input), expected);
    }

    void runTest() override
    {
        beginTest ("fenced block with a tag and code on the opening line; prose outside is ignored");
        check ("Here:\n```openui root = Stack([t])\nt = Text(\"a\")\n```\nbye",
               "root = Stack([t])\nt = Text(\"a\")");

        beginTest ("an unterminated fence runs to the end of the text");
        check ("```openui\nroot = Stack([])\nt = 1", "root = Stack([])\nt = 1");

        beginTest ("a fence line inside a double-quoted string does not close the block");
        check ("```openui\na = Text(\"x\n```\")\n```", "a = Text(\"x\n```\")");

        beginTest ("an openui-js block is skipped");
        check ("```openui\nroot = Stack([])\n```\n```openui-js\nconst x = 1\n```", "root = Stack([])");

        beginTest ("two blocks are joined with a newline");
        check ("```openui\nroot = Stack([b])\n```\ntext\n```openui\nb = Text(\"B\")\n```",
               "root = Stack([b])\nb = Text(\"B\")");

        beginTest ("apostropheInProse: a quote in prose does not open a string");
        check ("Here's your page:\nroot = Stack([]) # the page\nt = 1", "Here's your page:\nroot = Stack([])\nt = 1");

        beginTest ("comments are stripped outside strings, kept inside them");
        check ("a = 1 # c\n// whole\nb = \"x // y\"\nc = \"m\n# kept\"",
               "a = 1\n\nb = \"x // y\"\nc = \"m\n# kept\"");
        check ("u = Text('b # not a comment either')", "u = Text('b # not a comment either')");

        beginTest ("marker lines: only content sections are kept");
        check ("]]>openui:content\nroot = Stack([])\n]]>openui:context\n{\"a\":1}\n]]>openui:end", "root = Stack([])");

        beginTest ("empty and whitespace-only text prepares to nothing");
        check ("", "");
        check (" \n\t ", "");
    }
};

static PrepareTests prepareTests;
