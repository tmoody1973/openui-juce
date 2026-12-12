#include "LangAdapter.h"
#include "Compare.h"

namespace openui::fixtures
{
    LangAdapter::LangAdapter (const juce::File& fixturesRoot)
        : library (lang::Library::fromJson (juce::JSON::parse (fixturesRoot.getChildFile ("library.json"))))
    {
        // library.json declares @Upper(text) without an implementation; a runner supplies it.
        functions["Upper"] = [] (const juce::Array<juce::var>& args) { return juce::var (lang::toJsString (args[0]).toUpperCase()); };
    }

    lang::Evaluated LangAdapter::evaluateChunks (const juce::StringArray& chunks) const
    {
        lang::StreamParser parser;

        for (const auto& chunk : chunks)
            parser.push (chunk);

        parser.end();
        return evaluateSnapshot (parser.snapshot());
    }

    namespace
    {
        juce::var mismatch (const juce::String& key, const juce::String& why)
        {
            auto* marker = new juce::DynamicObject();
            marker->setProperty (key, why);
            return marker;
        }
    }

    juce::var LangAdapter::runProgram (const FixtureCase& c)
    {
        if (! library || c.editing || c.validation)
            return {};

        if (! c.streaming)
        {
            const auto evaluated = evaluateChunks ({ c.dir.getChildFile ("input.oui").loadFileAsString() });
            const auto result = lang::toCanonical (evaluated);

            // Spec 9.2 and fixtures README: serialize, parse again, expect the same root.
            if (c.name.contains ("-roundtrip-"))
            {
                const auto again = canonical ({ lang::serializeProgram (evaluated, *library) });

                if (const auto same = compareCanonical (again["root"], result["root"]); ! same.pass)
                    return mismatch ("roundtripMismatch", same.why);
            }

            return result;
        }

        const auto parsed = juce::JSON::parse (c.dir.getChildFile ("chunks.json"));

        if (! parsed.isArray())
            return {};

        juce::StringArray chunks;

        for (const auto& chunk : *parsed.getArray())
            chunks.add (chunk.toString());

        const auto streamed = canonical (chunks);
        const auto batch = canonical ({ chunks.joinIntoString ({}) });

        // Spec 4: streaming equals parsing. A disagreement fails the case with its reason.
        if (const auto same = compareCanonical (streamed, batch); ! same.pass)
            return mismatch ("streamBatchMismatch", same.why);

        return streamed;
    }
}
