#include "../../apps/sixteen/SixteenPrompt.h"

#include <openui_audio/openui_audio.h>
#include <SixteenKitData.h>

// R12: the exported LibrarySpecs are current, and the C++ prompt generator matches the reference generator
// (@openuidev/lang-core 1.3.0) byte for byte. Prompt goldens come only from the reference:
//   node tools/export-library/prompt.mjs <spec.json> <options.json> > <name>.prompt.txt
// OPENUI_UPDATE_GOLDEN=1 rewrites the spec and options exports (never a prompt golden) and passes.
class SpecExportTests final : public juce::UnitTest
{
public:
    SpecExportTests() : juce::UnitTest ("Spec export and system prompt", "spec_export") {}

    void runTest() override
    {
        openui::render::ComponentRegistry standard;
        openui::render::registerStandardComponents (standard);

        openui::audio::PadServices services;   // no Pad is ever created here
        openui::render::ComponentRegistry sixteen;
        openui::render::registerStandardComponents (sixteen);
        openui::audio::registerPadComponents (sixteen, services);

        const auto manifest = kitManifest();

        beginTest ("standard spec export is current");
        expectFileHolds (repoFile ("openui-spec.json"), pretty (standard.librarySpec()));

        beginTest ("sixteen spec export is current");
        {
            const auto spec = sixteenLibrarySpec (sixteen);
            expectFileHolds (repoFile ("apps/sixteen/openui-spec.json"), pretty (spec));
            expectFileHolds (golden ("sixteen.options.json"), pretty (sixteenPromptOptions (manifest)));

            expectEquals (spec["id"].toString(), juce::String ("sixteen"));
            expectEquals (spec["version"].toString(), juce::String ("0.7.0"));
            expectEquals (spec["root"].toString(), juce::String ("Stack"));
            expectEquals (spec["schema"]["$defs"]["PadGrid"]["properties"]["pads"]["items"]["$ref"].toString(), juce::String ("#/$defs/Pad"));
            expect (spec["schema"]["$defs"].hasProperty ("Pad"));   // the $ref resolves inside the exported file
        }

        beginTest ("standard prompt matches the reference");
        expectMatchesReference (openui::lang::generateSystemPrompt (standard.librarySpec(), readJson (golden ("standard.options.json"))),
                                golden ("standard.prompt.txt"));

        beginTest ("sixteen prompt matches the reference");
        expectMatchesReference (sixteenSystemPrompt (sixteen, manifest), golden ("sixteen.prompt.txt"));

        beginTest ("prompt branches the products do not use match the reference");
        expectMatchesReference (openui::lang::generateSystemPrompt (readJson (golden ("extras.spec.json")), readJson (golden ("extras.options.json"))),
                                golden ("extras.prompt.txt"));

        beginTest ("prompt is deterministic");
        expect (sixteenSystemPrompt (sixteen, manifest) == sixteenSystemPrompt (sixteen, manifest));

        beginTest ("sixteen prompt names the kit");
        {
            const auto prompt = sixteenSystemPrompt (sixteen, manifest);
            expect (prompt.contains ("1 Kick deep"));
            expect (prompt.contains ("16 Blip"));
            expect (! prompt.contains ("]]>openui:"));
        }
    }

private:
    static juce::var kitManifest()
    {
        int size = 0;
        const auto* json = SixteenKitData::getNamedResource ("manifest_json", size);
        return juce::JSON::parse (juce::String::fromUTF8 (json, size));
    }

    static juce::File repoFile (const char* path)  { return juce::File (OPENUI_REPO_ROOT).getChildFile (path); }
    static juce::File golden (const char* name)     { return juce::File (OPENUI_SPEC_EXPORT_GOLDEN_DIR).getChildFile (name); }

    static juce::String pretty (const juce::var& v)  { return juce::JSON::toString (v) + "\n"; }
    static juce::var readJson (const juce::File& f)  { return juce::JSON::parse (f.loadFileAsString()); }

    /** The first line where the two differ, for a readable failure. */
    static juce::String firstDifference (const juce::String& actual, const juce::String& expected)
    {
        const auto a = juce::StringArray::fromLines (actual), e = juce::StringArray::fromLines (expected);

        for (int i = 0; i < juce::jmax (a.size(), e.size()); ++i)
            if (a[i] != e[i])
                return "line " + juce::String (i + 1) + "\n  got:      " + a[i] + "\n  expected: " + e[i];

        return "the line breaks";
    }

    void expectFileHolds (const juce::File& file, const juce::String& text)
    {
        if (juce::SystemStats::getEnvironmentVariable ("OPENUI_UPDATE_GOLDEN", {}) == "1")
            expect (file.replaceWithData (text.toRawUTF8(), text.getNumBytesAsUTF8()), "could not write " + file.getFullPathName());

        const auto onDisk = file.loadFileAsString();
        expect (onDisk == text, file.getFileName() + " is stale (OPENUI_UPDATE_GOLDEN=1 rewrites it): " + firstDifference (text, onDisk));
    }

    void expectMatchesReference (const juce::String& prompt, const juce::File& goldenPrompt)
    {
        expect (goldenPrompt.existsAsFile(), goldenPrompt.getFileName() + " is missing");
        const auto reference = goldenPrompt.loadFileAsString();
        expect (prompt == reference, goldenPrompt.getFileName() + " differs from the reference at " + firstDifference (prompt, reference));
    }
};

static SpecExportTests specExportTests;
