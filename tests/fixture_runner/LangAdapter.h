#pragma once

#include "Adapter.h"
#include <openui_juce/openui_juce.h>

namespace openui::fixtures
{
    /** Runs program cases through openui::lang: input.oui as a batch parse, chunks.json pushed
        chunk by chunk (and checked against a batch parse of the joined chunks), editing cases
        as the merge of patch.oui into input.oui; validation.json cases check firstFailingRule. Level-2 interaction checks are
        InteractionRunner's, with this adapter's library and functions. */
    class LangAdapter final : public Adapter
    {
    public:
        /** Loads library.json from the fixtures folder; `isValid()` is false if it cannot. */
        explicit LangAdapter (const juce::File& fixturesRoot);

        bool isValid() const  { return library.has_value(); }
        const lang::Library& getLibrary() const  { return *library; }
        const lang::FunctionMap& getFunctions() const  { return functions; }
        juce::var runProgram (const FixtureCase&) override;

        lang::Evaluated evaluateSnapshot (const lang::ProgramSnapshot& s) const  { return lang::evaluate (s, *library, functions); }

        /** The evaluated result of streaming `chunks` and ending the stream. */
        lang::Evaluated evaluateChunks (const juce::StringArray& chunks) const;
        juce::var canonical (const juce::StringArray& chunks) const  { return lang::toCanonical (evaluateChunks (chunks)); }

    private:
        static juce::var runValidation (const FixtureCase&);
        juce::var runEditing (const FixtureCase&) const;
        std::optional<lang::Library> library;
        lang::FunctionMap functions;
    };
}
