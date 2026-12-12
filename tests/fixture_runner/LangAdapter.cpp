#include "LangAdapter.h"
#include "Compare.h"

#include <regex>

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

    // validation.json: { cases: [{ rules, value, valid }] }. Only pass or fail is compared (fixtures README).
    juce::var LangAdapter::runValidation (const FixtureCase& c)
    {
        const auto parsed = juce::JSON::parse (c.dir.getChildFile ("validation.json"));
        const auto& cases = parsed["cases"];

        if (! cases.isArray())
            return {};

        for (int i = 0; i < cases.size(); ++i)
        {
            const auto& row = cases[i];
            const auto failed = lang::firstFailingRule (row["value"], row["rules"]);

            if (failed.has_value() == (bool) row["valid"])
                return mismatch ("validationMismatch", "case " + juce::String (i) + ": expected valid=" + juce::String ((bool) row["valid"] ? "true" : "false")
                                                       + ", first failing rule " + failed.value_or ("none"));
        }

        return new juce::DynamicObject();
    }

    // Editing: merge patch.oui into input.oui, then run the merged text as a program case. The
    // statement names are read as the reference runner reads them: `^(\$?\w+)\s*=(?!=)` per line.
    juce::var LangAdapter::runEditing (const FixtureCase& c) const
    {
        const auto merged = lang::mergeProgram (c.dir.getChildFile ("input.oui").loadFileAsString(),
                                                c.dir.getChildFile ("patch.oui").loadFileAsString());
        auto result = canonical ({ merged });
        static const std::regex statementName (R"(^(\$?\w+)\s*=(?!=))");
        juce::Array<juce::var> names;

        for (const auto& line : juce::StringArray::fromLines (merged))
        {
            std::smatch m;
            const auto text = line.toStdString();

            if (std::regex_search (text, m, statementName))
                names.add (juce::String (m[1].str()));
        }

        if (auto* o = result.getDynamicObject())
            o->setProperty ("statements", names);

        return result;
    }

    juce::var LangAdapter::runProgram (const FixtureCase& c)
    {
        if (c.validation)
            return runValidation (c);

        if (! library)
            return {};

        if (c.editing)
            return runEditing (c);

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
