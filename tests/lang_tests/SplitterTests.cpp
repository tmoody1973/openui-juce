#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class SplitterTests final : public juce::UnitTest
{
public:
    SplitterTests() : juce::UnitTest ("Splitter", "lang") {}

    /** Each span's trimmed text, then `+` when complete or `~` when not, joined by " | ". */
    static juce::String spans (const juce::String& text, bool ended)
    {
        const auto u = toU32 (text);
        juce::StringArray parts;

        for (const auto& s : splitStatements (u, ended))
            parts.add (fromU32 (u.data() + s.begin, (size_t) (s.end - s.begin)).trim() + (s.complete ? "+" : "~"));

        return parts.joinIntoString (" | ");
    }

    void runTest() override
    {
        beginTest ("a newline inside brackets continues the statement");
        expectEquals (spans ("a = Stack([\n  b,\n  c\n])\nd = 1\n", true), juce::String ("a = Stack([\n  b,\n  c\n])+ | d = 1+"));
        expectEquals (spans ("o = {k:\n 1}\n", true), juce::String ("o = {k:\n 1}+"));

        beginTest ("a raw newline inside a string continues the statement");
        expectEquals (spans ("t = \"a\nb\"\nu = 2", true), juce::String ("t = \"a\nb\"+ | u = 2+"));

        beginTest ("the multi-line ternary of spec 1.4 is one statement");
        expectEquals (spans ("status = $count > 0\n  ? \"Has items\"\n  : \"Empty\"\nx = 1", true),
                      juce::String ("status = $count > 0\n  ? \"Has items\"\n  : \"Empty\"+ | x = 1+"));

        beginTest ("a boundary waits for the next line's first character");
        expectEquals (spans ("a = 1\n", false), juce::String ("a = 1~"));
        expectEquals (spans ("a = 1\n  ", false), juce::String ("a = 1~"));
        expectEquals (spans ("a = 1\n", true), juce::String ("a = 1+"));
        expectEquals (spans ("a = 1\nb", false), juce::String ("a = 1+ | b~"));

        beginTest ("two statements");
        expectEquals (spans ("a = 1\nb = 2\n", true), juce::String ("a = 1+ | b = 2+"));

        beginTest ("an open ternary continues the statement");
        expectEquals (spans ("a = x ?\n", false), juce::String ("a = x ?~"));
        expectEquals (spans ("a = x ?\n 1 :\n 2\nb = 1", false), juce::String ("a = x ?\n 1 :\n 2+ | b = 1~"));

        beginTest ("a prose line is its own span and its quote opens nothing");
        expectEquals (spans ("Here's it:\nroot = 1\n", true), juce::String ("Here's it:+ | root = 1+"));

        beginTest ("the tail is incomplete until the stream ends");
        expectEquals (spans ("a = Stack([b", false), juce::String ("a = Stack([b~"));
        expectEquals (spans ("a = Stack([b", true), juce::String ("a = Stack([b+"));
    }
};

static SplitterTests splitterTests;
