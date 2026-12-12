#include "StreamParser.h"
#include "Parser.h"
#include "Prepare.h"
#include "Splitter.h"

#include <map>

namespace openui::lang
{
    void StreamParser::push (const juce::String& chunk)
    {
        if (ended)
            reset();   // chunks after the end signal are a new stream (spec 4 rule 7)

        raw += chunk;
        dirty = true;
    }

    void StreamParser::end()
    {
        ended = true;
        update();
        dirty = false;
    }

    void StreamParser::reset()
    {
        raw = {};
        dirty = false;
        prepared.clear();
        completedEnd = 0;
        completed.clear();
        pending.clear();
        pendingNeededClose = false;
        ended = false;
    }

    void StreamParser::update()
    {
        auto next = toU32 (prepareSource (raw));
        const auto keep = (size_t) completedEnd;

        // Rule 4: the completed prefix must still be a prefix, or everything is parsed again.
        if (next.size() < keep || next.compare (0, keep, prepared, 0, keep) != 0)
        {
            completedEnd = 0;
            completed.clear();
        }

        prepared = std::move (next);
        pending.clear();
        pendingNeededClose = false;

        const auto base = (size_t) completedEnd;
        const U32 rest = prepared.substr (base);

        for (const auto& span : splitStatements (rest, ended))
        {
            auto statement = parseStatement (fromU32 (rest.data() + span.begin, (size_t) (span.end - span.begin)), true);

            // Only the tail can need implicit closing: a completed span has balanced brackets.
            pendingNeededClose = statement && statement->neededImplicitClose;

            if (span.complete)
            {
                completedEnd = (int) base + span.end;

                if (statement)
                    completed.push_back (std::make_unique<Statement> (std::move (*statement)));
            }
            else if (statement)
            {
                pending.push_back (std::make_unique<Statement> (std::move (*statement)));
            }
        }
    }

    bool StreamParser::isOpen (const juce::String& name)
    {
        if (dirty)
        {
            update();
            dirty = false;
        }

        for (const auto& s : pending)
            if (s->name == name && s->neededImplicitClose)   // brackets and strings all closed: its arguments are final
                return true;

        return false;
    }

    ProgramSnapshot StreamParser::snapshot()
    {
        if (dirty)
        {
            update();
            dirty = false;
        }

        ProgramSnapshot snap;
        snap.ended = ended;
        snap.hasText = raw.trim().isNotEmpty();
        snap.incomplete = pendingNeededClose;

        std::map<juce::String, size_t> slot;

        auto add = [&] (const Statement& s, bool isPending)
        {
            const auto found = slot.find (s.name);

            if (found == slot.end())
            {
                slot[s.name] = snap.statements.size();
                snap.statements.push_back (&s);
            }
            else if (! (isPending && s.neededImplicitClose))   // rule 3
            {
                snap.statements[found->second] = &s;           // spec 2.4: the later one wins
            }
        };

        for (const auto& s : completed)
            add (*s, false);

        for (const auto& s : pending)
            add (*s, true);

        return snap;
    }
}
