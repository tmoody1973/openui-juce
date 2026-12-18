#pragma once

#include "Ast.h"
#include "Text.h"
#include <vector>

namespace openui::lang
{
    /** The program after the latest chunk: one statement per name (a later definition takes
        the earlier one's place, spec 2.4, except rule 3 of section 4), in first-seen order.
        The pointers belong to the StreamParser: a completed statement's pointer stays valid until
        reset(); a pending one's only until the next snapshot() or end() after more text arrives. */
    struct ProgramSnapshot
    {
        std::vector<const Statement*> statements;
        bool incomplete = false;   // the text ended inside an unclosed string or bracket
        bool ended = false;        // the host ended the stream
        bool hasText = false;      // the response had non-whitespace text
    };

    /** Spec section 4. A batch parse is `push (all); end();` — there is no second parser. */
    class StreamParser
    {
    public:
        /** Appends text. Parsing waits for the next snapshot() or end(), so a stream of many small
            chunks costs one parse per snapshot (one per display frame), not one per chunk. */
        void push (const juce::String& chunk);
        void end();
        void reset();
        ProgramSnapshot snapshot();

        /** True while the statement `name` is the unfinished tail of the text (m3-rulings.md Ruling 24): a bracket or string is still open (Statement::neededImplicitClose), so its
            arguments, and with them a component's name or binding, may still be half-written. */
        bool isOpen (const juce::String& name);

    private:
        void update();

        juce::String raw;
        U32 prepared;
        int completedEnd = 0;
        std::vector<std::unique_ptr<Statement>> completed, pending;
        bool pendingNeededClose = false, ended = false, dirty = false;
    };
}
