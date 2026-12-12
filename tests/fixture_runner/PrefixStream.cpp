#include "PrefixStream.h"
#include "Compare.h"

namespace openui::fixtures
{
    namespace
    {
        /** The program text of a case, or nothing when it has none (an editing case's is input.oui). */
        std::optional<juce::String> programText (const FixtureCase& c)
        {
            if (c.validation)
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

        /** No tools: a query in an editing case reports tool-not-found, which is all this check needs. */
        struct NoTools final : lang::ToolProvider
        {
            juce::StringArray toolNames() const override  { return {}; }
            void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override  { done ({ false, {}, "tool-error", "no tools" }); }
        };

        /** Feeds `text` to `push` one character at a time. False, with `why` set, if anything threw. */
        template <typename Push>
        bool feedCharacters (const juce::String& text, Push&& push, juce::String& why)
        {
            int at = 0;

            try
            {
                for (auto p = text.getCharPointer(); ! p.isEmpty(); ++at)
                    push (juce::String::charToString (p.getAndAdvance()));

                return true;
            }
            catch (const std::exception& e)
            {
                why = "exception after character " + juce::String (at) + ": " + e.what();
            }
            catch (...)
            {
                why = "unknown exception after character " + juce::String (at);
            }

            return false;
        }

        /** Editing: input.oui loaded whole, patch.oui pushed one character at a time (design 6.6). */
        void runPatchStream (const LangAdapter& adapter, const FixtureCase& c, PrefixStreamResult& result)
        {
            const auto input = c.dir.getChildFile ("input.oui").loadFileAsString();
            const auto patch = c.dir.getChildFile ("patch.oui").loadFileAsString();
            NoTools tools;
            lang::Runtime rt (adapter.getLibrary(), adapter.getFunctions(), tools);
            rt.push (input);
            rt.end();
            rt.beginPatch();

            if (! feedCharacters (patch, [&] (const juce::String& ch) { rt.pushPatch (ch); }, result.why))
            {
                result.crashed = true;
                result.why = "patch: " + result.why;
                return;
            }

            rt.endPatch();

            if (const auto expected = lang::mergeProgram (input, patch); rt.programText() != expected)
            {
                result.mismatched = true;
                result.why = "patch: programText() differs from mergeProgram (input, patch):\n" + rt.programText() + "\n--- expected\n" + expected;
            }
        }
    }

    PrefixStreamResult runPrefixStream (const LangAdapter& adapter, const FixtureCase& c)
    {
        PrefixStreamResult result;
        const auto text = programText (c);

        if (! adapter.isValid())
        {
            result.why = "the fixture library did not load";
            return result;
        }

        if (! text)
        {
            result.why = c.validation ? "validation rules only, no program" : "chunks.json missing or invalid";
            return result;
        }

        result.supported = true;
        lang::StreamParser parser;

        const auto pushed = feedCharacters (*text, [&] (const juce::String& ch)
        {
            parser.push (ch);
            lang::toCanonical (adapter.evaluateSnapshot (parser.snapshot()));
        }, result.why);

        if (! pushed)
        {
            result.crashed = true;
            return result;
        }

        parser.end();
        const auto streamed = lang::toCanonical (adapter.evaluateSnapshot (parser.snapshot()));
        const auto batch = adapter.canonical ({ *text });

        if (const auto same = compareCanonical (streamed, batch); ! same.pass)
        {
            result.mismatched = true;
            result.why = same.why;
            return result;
        }

        if (c.editing)
            runPatchStream (adapter, c, result);

        return result;
    }
}
