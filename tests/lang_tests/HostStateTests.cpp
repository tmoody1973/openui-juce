#include "RuntimeTestSupport.h"

using namespace openui::lang;
using namespace runtime_tests;

// Who wrote each $variable, and names the host (not the program) owns.
class HostStateTests final : public juce::UnitTest
{
public:
    HostStateTests() : juce::UnitTest ("Host state", "lang") {}

    struct Write { juce::String name; juce::var value; WriteSource source; };

    static juce::String sourceName (WriteSource s)
    {
        switch (s) { case WriteSource::control: return "control"; case WriteSource::action: return "action";
                     case WriteSource::reset: return "reset"; case WriteSource::host: return "host"; }
        return "?";
    }

    void runTest() override
    {
        const auto lib = Library::fromJson (juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json")));
        expect (lib.has_value(), "the fixture library parses");

        beginTest ("a declared default never reaches a host-owned name");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.setHostOwned ({ "$pad1_cutoff" });
            rt.setHostState ("$pad1_cutoff", 1200);
            const juce::String program = "$pad1_cutoff = 500\nroot = Stack([])\n";
            rt.push (program);
            rt.end();
            expectEquals ((int) rt.store().get ("$pad1_cutoff"), 1200);
            rt.push (program);   // a re-parse of the same program
            rt.end();
            expectEquals ((int) rt.store().get ("$pad1_cutoff"), 1200);
        }

        beginTest ("sources are reported");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            std::vector<Write> writes;
            rt.onStateWrite = [&] (const juce::String& n, const juce::var& v, WriteSource s) { writes.push_back ({ n, v, s }); };
            rt.push ("$x = 7\nroot = Stack([go])\ngo = Button(\"Go\", Action([@Set($x, 3), @Reset($x)]))\n");
            rt.end();
            expect (writes.empty(), "defaults fire nothing");

            rt.setState ("$x", 1);
            expectEquals ((int) writes.size(), 1);
            check (writes, 0, "$x", 1, WriteSource::control);

            writes.clear();
            rt.trigger ("Go", {}, rt.current().root["children"][0]["action"]);
            expectEquals ((int) writes.size(), 2);
            check (writes, 0, "$x", 3, WriteSource::action);
            check (writes, 1, "$x", 7, WriteSource::reset);

            writes.clear();
            rt.setHostState ("$x", 9);
            expectEquals ((int) writes.size(), 1);
            check (writes, 0, "$x", 9, WriteSource::host);
            expectEquals ((int) rt.store().get ("$x"), 9);

            writes.clear();
            rt.setHostState ("$x", 9);   // the same value again changes nothing
            expect (writes.empty(), "an unchanged write fires nothing");
        }

        beginTest ("reset of a host-owned name leaves the store to the host");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            std::vector<Write> writes;
            rt.setHostOwned ({ "$x" });
            rt.push ("$x = 7\nroot = Stack([go])\ngo = Button(\"Go\", Action([@Reset($x)]))\n");
            rt.end();
            rt.setHostState ("$x", 9);
            rt.onStateWrite = [&] (const juce::String& n, const juce::var& v, WriteSource s) { writes.push_back ({ n, v, s }); };
            rt.trigger ("Go", {}, rt.current().root["children"][0]["action"]);
            expectEquals ((int) writes.size(), 1);

            if (! writes.empty())
            {
                expectEquals (writes[0].name, juce::String ("$x"));
                expect (writes[0].value.isVoid(), "the host decides, so no value");
                expectEquals (sourceName (writes[0].source), sourceName (WriteSource::reset));
            }

            expectEquals ((int) rt.store().get ("$x"), 9);
        }

        beginTest ("defaults fire nothing");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            int fired = 0;
            rt.onStateWrite = [&] (const juce::String&, const juce::var&, WriteSource) { ++fired; };
            rt.setHostOwned ({ "$h" });
            rt.push ("$a = 1\n$h = 2\n$b = \"s\"\nroot = Stack([])\n");
            rt.end();
            expectEquals (fired, 0);
        }

        beginTest ("a host batch evaluates once (final review I1)");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            rt.setHostOwned ({ "$a", "$b", "$c" });
            rt.push ("root = Stack([])\n");
            rt.end();

            int changes = 0;
            std::vector<Write> writes;
            rt.onChange = [&] { ++changes; };
            rt.onStateWrite = [&] (const juce::String& n, const juce::var& v, WriteSource s) { writes.push_back ({ n, v, s }); };

            rt.setHostStates ({ { "$a", 1 }, { "$b", 2 }, { "$c", 3 } });
            expectEquals (changes, 1, "three names, one evaluation");
            expectEquals ((int) writes.size(), 3, "each changed name still fires once");
            check (writes, 0, "$a", 1, WriteSource::host);
            check (writes, 2, "$c", 3, WriteSource::host);
            expectEquals ((int) rt.store().get ("$b"), 2);

            changes = 0;
            writes.clear();
            rt.setHostStates ({ { "$a", 1 }, { "$b", 2 } });
            expectEquals (changes, 0, "an unchanged batch evaluates nothing");
            expect (writes.empty());

            rt.setHostStates ({ { "$a", 1 }, { "$b", 5 } });
            expectEquals (changes, 1, "one changed name in a batch: one evaluation");
            expectEquals ((int) writes.size(), 1);
        }

        beginTest ("reportHostDiagnostic joins the diagnostics the host can read");
        {
            RecordingProvider tools;
            Runtime rt (*lib, {}, tools);
            Diagnostic d;
            d.code = "runtime-error";
            d.message = "wrong kind";
            rt.reportHostDiagnostic (d);
            expectEquals ((int) rt.actionErrors().size(), 1);
        }
    }

private:
    void check (const std::vector<Write>& w, size_t i, const char* name, int value, WriteSource source)
    {
        if (i >= w.size())
        {
            expect (false, "missing write");
            return;
        }

        expectEquals (w[i].name, juce::String (name));
        expectEquals ((int) w[i].value, value);
        expectEquals (sourceName (w[i].source), sourceName (source));
    }
};

static HostStateTests hostStateTests;
