// Conformance runner for spec/fixtures/1.0.
//
//   fixture_runner [--fixtures <dir>] [--area <name>]... [--require <n>] [--verbose] [--prefix-stream]
//
// Prints one line per area, then "program P of M" (level 1), "replay R of I" (the cases with
// interactions.json) and "P+R combined: N of M", where a case counts only when every check in its
// folder passed (decision 004). Exits non-zero only when --require n is given and fewer than n
// cases pass combined. --area may be repeated.
//
// --prefix-stream instead feeds every program case one character at a time (R4), and an editing
// case's patch too, and prints "prefix-stream: N cases, S skipped, C crashes, M mismatches"
// (--verbose lists each skipped case and why); it exits non-zero on any crash or mismatch.

#include "Compare.h"
#include "InteractionRunner.h"
#include "LangAdapter.h"
#include "PrefixStream.h"

#include <iostream>
#include <map>

namespace openui::fixtures
{
    namespace
    {
        struct Options
        {
            juce::File fixtures { OPENUI_FIXTURES_DIR };
            juce::StringArray areas;
            int require = -1;
            bool verbose = false, prefixStream = false;
        };

        bool parseOptions (int argc, char* argv[], Options& options)
        {
            for (int i = 1; i < argc; ++i)
            {
                const juce::String arg (argv[i]);
                const bool hasValue = i + 1 < argc;

                if (arg == "--fixtures" && hasValue)      options.fixtures = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[++i]));
                else if (arg == "--area" && hasValue)     options.areas.add (argv[++i]);
                else if (arg == "--require" && hasValue)  options.require = juce::String (argv[++i]).getIntValue();
                else if (arg == "--verbose")              options.verbose = true;
                else if (arg == "--prefix-stream")        options.prefixStream = true;
                else
                {
                    std::cerr << "unknown or incomplete argument: " << arg << "\n";
                    return false;
                }
            }

            if (! options.fixtures.isDirectory())
            {
                std::cerr << "fixtures folder not found: " << options.fixtures.getFullPathName() << "\n";
                return false;
            }

            return true;
        }

        CompareResult runCase (Adapter& adapter, const FixtureCase& c)
        {
            if (c.validation)
            {
                const auto outcome = adapter.runProgram (c);

                if (outcome.isVoid())
                    return { false, "not supported by adapter" };

                if (auto* marker = outcome.getDynamicObject(); marker != nullptr && marker->hasProperty ("validationMismatch"))
                    return { false, marker->getProperty ("validationMismatch").toString() };

                return { true, {} };
            }

            const auto expected = juce::JSON::parse (c.dir.getChildFile ("expected.json"));

            if (expected.isVoid())
                return { false, "expected.json missing or invalid" };

            const auto actual = adapter.runProgram (c);

            if (actual.isVoid())
                return { false, "not supported by adapter" };

            return compareCanonical (actual, expected);
        }

        int runPrefixStreams (const LangAdapter& adapter, const std::vector<FixtureCase>& cases, bool verbose)
        {
            int count = 0, skipped = 0, crashes = 0, mismatches = 0;

            for (const auto& c : cases)
            {
                const auto r = runPrefixStream (adapter, c);

                if (! r.supported)
                {
                    ++skipped;

                    if (verbose)
                        std::cout << "SKIP " << c.area << "/" << c.name << ": " << r.why << "\n";

                    continue;
                }

                ++count;
                crashes += r.crashed ? 1 : 0;
                mismatches += r.mismatched ? 1 : 0;

                if (verbose && (r.crashed || r.mismatched))
                    std::cout << (r.crashed ? "CRASH " : "MISMATCH ") << c.area << "/" << c.name << ": " << r.why << "\n";
            }

            std::cout << "prefix-stream: " << count << " cases, " << skipped << " skipped, " << crashes << " crashes, " << mismatches << " mismatches\n";
            return crashes + mismatches == 0 ? 0 : 1;
        }
    }

    static int run (int argc, char* argv[])
    {
        Options options;

        if (! parseOptions (argc, argv, options))
            return 2;

        LangAdapter adapter (options.fixtures);

        if (! adapter.isValid())
        {
            std::cerr << "library.json missing or invalid in " << options.fixtures.getFullPathName() << "\n";
            return 2;
        }

        std::vector<FixtureCase> cases;

        for (auto& c : discoverCases (options.fixtures))
            if (options.areas.isEmpty() || options.areas.contains (c.area))
                cases.push_back (std::move (c));

        if (options.prefixStream)
            return runPrefixStreams (adapter, cases, options.verbose);

        std::map<juce::String, std::pair<int, int>> perArea;   // area -> (combined passed, total)
        int programPassed = 0, replayPassed = 0, replayTotal = 0, passed = 0, total = 0;

        for (const auto& c : cases)
        {
            const auto program = runCase (adapter, c);
            juce::StringArray replayDiffs;

            if (c.interactions)
                replayDiffs = runInteractions (c, adapter.getLibrary(), adapter.getFunctions());

            // Decision 004: a case counts only when every check in its folder passes.
            const bool replayOk = replayDiffs.isEmpty();
            auto& [areaPassed, areaTotal] = perArea[c.area];
            ++areaTotal;
            ++total;
            programPassed += program.pass ? 1 : 0;
            replayTotal += c.interactions ? 1 : 0;
            replayPassed += c.interactions && replayOk ? 1 : 0;

            if (program.pass && replayOk)
            {
                ++areaPassed;
                ++passed;
            }

            if (options.verbose && ! program.pass)
                std::cout << "FAIL " << c.area << "/" << c.name << ": " << program.why << "\n";

            if (options.verbose && ! replayOk)
                std::cout << "FAIL " << c.area << "/" << c.name << "#interactions: " << replayDiffs.joinIntoString ("\n  ") << "\n";
        }

        for (const auto& [area, counts] : perArea)
            std::cout << area.paddedRight (' ', 12) << counts.first << "/" << counts.second << "\n";

        std::cout << "program " << programPassed << " of " << total << "\n"
                  << "replay " << replayPassed << " of " << replayTotal << "\n"
                  << "P+R combined: " << passed << " of " << total << "\n";

        // The reference runner asserts it found interaction cases; a full run that finds none has lost them.
        if (options.areas.isEmpty() && replayTotal == 0)
        {
            std::cerr << "no interaction cases found under " << options.fixtures.getFullPathName() << " (expected interactions.json files)\n";
            return 1;
        }

        if (options.require >= 0 && passed < options.require)
        {
            std::cerr << "required " << options.require << ", passed " << passed << "\n";
            return 1;
        }

        return 0;
    }
}

int main (int argc, char* argv[])
{
    return openui::fixtures::run (argc, argv);
}
