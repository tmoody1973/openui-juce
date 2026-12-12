#include "PrefixStream.h"
#include "Compare.h"

namespace openui::fixtures
{
    namespace
    {
        /** The program text of a case, or nothing when it has none. */
        std::optional<juce::String> programText (const FixtureCase& c)
        {
            if (c.editing || c.validation)
                return std::nullopt;

            if (! c.streaming)
                return c.dir.getChildFile ("input.oui").loadFileAsString();

            const auto chunks = juce::JSON::parse (c.dir.getChildFile ("chunks.json"));

            if (! chunks.isArray())
                return std::nullopt;

            juce::String joined;

            for (const auto& chunk : *chunks.getArray())
                joined << chunk.toString();

            return joined;
        }
    }

    PrefixStreamResult runPrefixStream (const LangAdapter& adapter, const FixtureCase& c)
    {
        PrefixStreamResult result;
        const auto text = programText (c);

        if (! text || ! adapter.isValid())
            return result;

        result.supported = true;
        lang::StreamParser parser;
        int at = 0;

        try
        {
            for (auto p = text->getCharPointer(); ! p.isEmpty(); ++at)
            {
                parser.push (juce::String::charToString (p.getAndAdvance()));
                lang::toCanonical (adapter.evaluateSnapshot (parser.snapshot()));
            }

            parser.end();
        }
        catch (const std::exception& e)
        {
            result.crashed = true;
            result.why = "exception after character " + juce::String (at) + ": " + e.what();
            return result;
        }
        catch (...)
        {
            result.crashed = true;
            result.why = "unknown exception after character " + juce::String (at);
            return result;
        }

        const auto streamed = lang::toCanonical (adapter.evaluateSnapshot (parser.snapshot()));
        const auto batch = adapter.canonical ({ *text });

        if (const auto same = compareCanonical (streamed, batch); ! same.pass)
        {
            result.mismatched = true;
            result.why = same.why;
        }

        return result;
    }
}
