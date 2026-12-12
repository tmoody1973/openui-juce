// Conformance runner for spec/fixtures/1.0.
//
//   fixture_runner [--fixtures <dir>] [--area <name>]... [--require <n>] [--verbose] [--prefix-stream]
//
// Prints one line per area and a final "N of M". Exits non-zero only when --require n
// is given and fewer than n cases pass. --area may be repeated.
//
// --prefix-stream instead feeds every program case one character at a time (R4) and prints
// "prefix-stream: N cases, C crashes, M mismatches"; it exits non-zero on any crash or mismatch.

#include "Compare.h"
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
            int count = 0, crashes = 0, mismatches = 0;

            for (const auto& c : cases)
            {
                const auto r = runPrefixStream (adapter, c);

                if (! r.supported)
                    continue;

                ++count;
                crashes += r.crashed ? 1 : 0;
                mismatches += r.mismatched ? 1 : 0;

                if (verbose && (r.crashed || r.mismatched))
                    std::cout << (r.crashed ? "CRASH " : "MISMATCH ") << c.area << "/" << c.name << ": " << r.why << "\n";
            }

            std::cout << "prefix-stream: " << count << " cases, " << crashes << " crashes, " << mismatches << " mismatches\n";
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

        std::map<juce::String, std::pair<int, int>> perArea;   // area -> (passed, total)
        int passed = 0, total = 0;

        for (const auto& c : cases)
        {
            const auto result = runCase (adapter, c);
            auto& [areaPassed, areaTotal] = perArea[c.area];
            ++areaTotal;
            ++total;

            if (result.pass)
            {
                ++areaPassed;
                ++passed;
            }
            else if (options.verbose)
            {
                std::cout << "FAIL " << c.area << "/" << c.name << ": " << result.why << "\n";
            }
        }

        for (const auto& [area, counts] : perArea)
            std::cout << area.paddedRight (' ', 12) << counts.first << "/" << counts.second << "\n";

        std::cout << passed << " of " << total << "\n";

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
