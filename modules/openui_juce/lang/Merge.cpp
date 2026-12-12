#include "Merge.h"
#include "Parser.h"
#include "Prepare.h"
#include "Reach.h"
#include "Splitter.h"

#include <algorithm>

namespace openui::lang
{
    namespace
    {
        struct MergeLine
        {
            juce::String name, text;
            bool complete = true;
        };

        using MergeProgram = std::vector<MergeLine>;

        /** The statement spans of a text, prepared (spec 1.2) and split (1.4), with their original
            text. A span the parser rejects (not `name =`, an empty value, nested too deep) is
            dropped, as the stream parser drops it, so it never replaces a good statement. */
        MergeProgram mergeLinesOf (const juce::String& raw, bool streamEnded)
        {
            const auto t = toU32 (prepareSource (raw));
            MergeProgram lines;

            for (const auto& span : splitStatements (t, streamEnded))
            {
                const auto begin = (size_t) span.begin, end = (size_t) span.end;

                if (! lang::startsStatement (t, begin, end))
                    continue;

                const auto text = fromU32 (t.data() + begin, end - begin).trimEnd();

                if (const auto parsed = parseStatement (text, true))   // the stream parser's own acceptance
                    lines.push_back ({ parsed->name, text, span.complete });
            }

            return lines;
        }

        /** Spec 7: a top-level patch statement whose whole value is the literal `null`. */
        bool isMergeDeletion (const MergeLine& line)
        {
            return line.text.fromFirstOccurrenceOf ("=", false, false).trim() == "null";
        }

        MergeProgram::iterator findMergeLine (MergeProgram& program, const juce::String& name)
        {
            return std::find_if (program.begin(), program.end(), [&] (const MergeLine& l) { return l.name == name; });
        }

        /** Replaces the statement of the same name in place, or appends a new name. */
        void putMergeLine (MergeProgram& program, const MergeLine& line)
        {
            if (auto it = findMergeLine (program, line.name); it != program.end())
                it->text = line.text;
            else
                program.push_back (line);
        }

        MergeProgram mergeBase (const juce::String& current)
        {
            MergeProgram program;

            for (const auto& line : mergeLinesOf (current, true))
                putMergeLine (program, line);   // one statement per name: the last definition wins

            return program;
        }

        juce::String joinMergeLines (const MergeProgram& program)
        {
            juce::StringArray texts;

            for (const auto& line : program)
                texts.add (line.text);

            return texts.joinIntoString ("\n");
        }

        /** Spec 7: with a `root`, drops what it cannot reach; state declarations stay. `root` must
            be in the parsed program, not merely in the text, or nothing is removed. */
        void removeUnreachable (MergeProgram& program)
        {
            StreamParser parser;
            parser.push (joinMergeLines (program));
            parser.end();
            const auto snapshot = parser.snapshot();

            if (std::none_of (snapshot.statements.begin(), snapshot.statements.end(),
                              [] (const Statement* s) { return s->name == "root"; }))
                return;

            const auto reached = reachableFrom (snapshot, "root");

            program.erase (std::remove_if (program.begin(), program.end(), [&] (const MergeLine& l)
                                           { return ! l.name.startsWithChar ('$') && reached.count (l.name) == 0; }),
                           program.end());
        }
    }

    juce::String mergeProgram (const juce::String& current, const juce::String& patch)
    {
        auto program = mergeBase (current);

        for (const auto& line : mergeLinesOf (patch, true))
        {
            if (! isMergeDeletion (line))
                putMergeLine (program, line);
            else if (auto it = findMergeLine (program, line.name); it != program.end())
                program.erase (it);
        }

        removeUnreachable (program);
        return joinMergeLines (program);
    }

    juce::String mergeProvisional (const juce::String& current, const juce::String& patchSoFar)
    {
        auto program = mergeBase (current);

        for (const auto& line : mergeLinesOf (patchSoFar, false))
        {
            if (isMergeDeletion (line))
                continue;   // deletions wait for the finished patch (design 6.6)

            if (line.complete || findMergeLine (program, line.name) == program.end())
                putMergeLine (program, line);
        }

        return joinMergeLines (program);
    }
}
