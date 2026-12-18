#include <openui_juce/openui_juce.h>

using namespace openui::transport;

class StoredMessageTests final : public juce::UnitTest
{
public:
    StoredMessageTests() : juce::UnitTest ("Stored messages", "transport") {}

    void runTest() override
    {
        beginTest ("round trip");
        {
            const juce::String program ("root = Stack([a])\na = TextContent(\"hi @there\")");
            auto context = new juce::DynamicObject();
            context->setProperty ("request", "pads");
            context->setProperty ("totalMs", 1234);

            const auto written = writeStoredMessage (program, juce::var (context), "sixteen@0.7.0");
            expect (written.contains ("library=sixteen%400.7.0"));

            const auto back = parseStoredMessage (written);
            expectEquals (back.content, program);
            expectEquals (back.library, juce::String ("sixteen@0.7.0"));
            expect (back.ended);
            expectEquals (back.context["request"].toString(), juce::String ("pads"));
            expectEquals ((int) back.context["totalMs"], 1234);
        }

        beginTest ("marker rules");
        {
            const auto midLine = parseStoredMessage ("]]>openui:content\nroot = X\nsee ]]>openui:end here\n]]>openui:end\n");
            expectEquals (midLine.content, juce::String ("root = X\nsee ]]>openui:end here"));   // not at line start: ordinary text
            expect (midLine.ended);

            const auto twice = parseStoredMessage ("]]>openui:content?library=a%401\nfirst\n]]>openui:context\n{\"n\":1}\n]]>openui:end\n"
                                                   "]]>openui:content?library=b%402\nsecond\n");
            expectEquals (twice.content, juce::String ("second"));      // the last content wins
            expectEquals (twice.library, juce::String ("b@2"));
            expect (twice.context.isVoid());                             // the earlier attempt's context and end are dropped
            expect (! twice.ended);

            const auto cutOff = parseStoredMessage ("partial answer ]]>openui:content\nrestart\n]]>openui:end");
            expectEquals (cutOff.content, juce::String ("restart"));    // a content marker mid-line starts a new line
            expect (cutOff.ended);

            const auto bare = parseStoredMessage ("root = Stack([])\nx = 1");
            expectEquals (bare.content, juce::String ("root = Stack([])\nx = 1"));   // no markers: all content
            expect (! bare.ended);

            const auto preamble = parseStoredMessage ("ignored\n]]>openui:content\nkept\n");
            expectEquals (preamble.content, juce::String ("kept"));     // text before the first marker loses to a content marker

            const auto unknown = parseStoredMessage ("]]>openui:content\nkept\n]]>openui:note?x=1\nskip me\n]]>openui:end\n");
            expectEquals (unknown.content, juce::String ("kept"));      // unknown kinds are stripped with their text
            expect (unknown.ended);

            const auto crlf = parseStoredMessage ("]]>openui:content\r\nline\r\n]]>openui:end\r\n");
            expectEquals (crlf.content, juce::String ("line"));
            expect (crlf.ended);
        }

        beginTest ("no end line means the stream died, content still returned");
        {
            const auto m = parseStoredMessage ("]]>openui:content?library=sixteen%400.7.0\nroot = Stack([])\n");
            expect (! m.ended);
            expectEquals (m.content, juce::String ("root = Stack([])"));
            expectEquals (m.library, juce::String ("sixteen@0.7.0"));
        }

        beginTest ("encoded and plain attributes, plus signs, unknown attributes");
        {
            expectEquals (parseStoredMessage ("]]>openui:content?x=1&library=a+b%40c&y=2\nz").library, juce::String ("a b@c"));
            expectEquals (parseStoredMessage ("]]>openui:content?library=s@1\nz").library, juce::String ("s@1"));   // unencoded @ accepted
        }
    }
};

static StoredMessageTests storedMessageTests;
