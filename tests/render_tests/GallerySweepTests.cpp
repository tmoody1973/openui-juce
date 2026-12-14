#include "GalleryCatalog.h"
#include "FormTestHarness.h"
#include "../fixture_runner/FixtureCase.h"
#include <map>

using namespace openui;
using namespace openui::formtest;

// Design 6.6 and 6.7: the gallery sweep finds every component of the vendored library that has a real factory
// (the same names the factory count counts), checks that a sample in apps/gallery/samples builds it (the name is in the evaluated tree), and streams
// each sample into a Panel one character at a time, expecting a clean result. There is no hand-kept list of
// components or samples: a new factory without a sample, or a sample that streams badly, turns this red.
// A task that adds factories raises its family's term below; gsFactoriesExpected is their sum.

namespace
{
    // One line per family, so parallel tracks edit different lines: each track raises its own term from 0.
    constexpr int gsBaseFactories = 55;   // Milestones 3 and 4
    constexpr int gsChartsFactories = 13;   // BarChart, HorizontalBarChart, Series, LineChart, AreaChart, RadarChart, PieChart, RadialChart, SingleStackedBarChart, Slice, ScatterChart, ScatterSeries, Point
    constexpr int gsMarkdownFactories = 1;
    constexpr int gsCardsFactories = 13;
    constexpr int gsFactoriesExpected = gsBaseFactories + gsChartsFactories + gsMarkdownFactories + gsCardsFactories;

    juce::var gsLibrary()
    {
        return juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));
    }

    void gsCollectNames (const juce::var& v, juce::StringArray& out)
    {
        if (const auto* c = lang::asComponent (v))
        {
            out.addIfNotAlreadyThere (c->type);

            for (const auto& p : c->getProperties())
                gsCollectNames (p.value, out);
        }
        else if (const auto* items = v.getArray())
        {
            for (const auto& item : *items)
                gsCollectNames (item, out);
        }
        else if (const auto* object = v.getDynamicObject())
        {
            for (const auto& p : object->getProperties())
                gsCollectNames (p.value, out);
        }
    }

    /** What streaming one sample character by character into a 600 wide Panel left behind. */
    struct GsResult
    {
        juce::StringArray names, fallbacks;
        int diagnostics = 0, preferredHeight = 0;
    };

    GsResult gsStream (const juce::String& program)
    {
        auto registry = fmRegistry();
        FmTools tools;
        render::Panel panel (registry, {}, tools);
        panel.setImageFetcher (fmCannedImages());   // every image URL gets a small PNG made in the test: no network
        panel.setSize (600, 600);

        for (int i = 0; i < program.length(); ++i)
        {
            panel.push (program.substring (i, i + 1));
            panel.flushForTesting();
        }

        panel.end();
        panel.flushForTesting();

        GsResult result;
        const auto& evaluated = panel.runtime().current();
        gsCollectNames (evaluated.root, result.names);
        const auto spec = gsLibrary();

        for (const auto& name : result.names)
            if (registry.find (name, spec) == nullptr)
                result.fallbacks.add (name);

        result.diagnostics = (int) panel.diagnostics().size();

        if (auto* root = panel.reconciler().find (evaluated.entry.isNotEmpty() ? evaluated.entry : juce::String ("(root)")))
            result.preferredHeight = root->getPreferredHeight (600);

        return result;
    }
}

struct GallerySweepTests : juce::UnitTest
{
    GallerySweepTests() : juce::UnitTest ("Gallery sweep", "render") {}

    void runTest() override
    {
        beginTest ("everyBuiltComponentStreamsClean");
        {
            const auto spec = gsLibrary();
            const auto registry = fmRegistry();
            juce::StringArray built;

            if (const auto* components = spec.getProperty ("components", {}).getDynamicObject())
                for (const auto& p : components->getProperties())
                    if (registry.find (p.name.toString(), spec) != nullptr)
                        built.add (p.name.toString());

            const auto samples = gallery::componentSamples();
            std::map<juce::String, GsResult> streamed;   // every sample, streamed once, up front
            juce::StringArray uncovered;
            int clean = 0;

            for (const auto& sample : samples)
                if (! sample.chunks.empty())
                    streamed[sample.title] = gsStream (sample.chunks.front());

            for (const auto& sample : samples)
            {
                if (sample.chunks.empty())
                    continue;

                const auto& r = streamed[sample.title];
                expectEquals (r.diagnostics, 0, sample.title + ": no diagnostics");
                expect (r.preferredHeight > 0, sample.title + ": the root has a height");
                expect (r.fallbacks.isEmpty(), sample.title + ": fallback for " + r.fallbacks.joinIntoString (", "));
            }

            for (const auto& name : built)
            {
                // Credit only a component the evaluated tree contains: a name in a string, a comment or a
                // statement root never reaches does not count.
                bool built_ = false;

                for (const auto& kv : streamed)
                    built_ = built_ || kv.second.names.contains (name);

                if (! built_)
                    uncovered.add (name);

                clean += built_ ? 1 : 0;
            }

            expect (uncovered.isEmpty(), "components with no gallery sample: " + uncovered.joinIntoString (", "));
            expectEquals (built.size(), gsFactoriesExpected, "the sweep sees every factory");
            const auto message = "gallery sweep: " + juce::String (clean) + " of " + juce::String (built.size());
            logMessage (message);
        }

        beginTest ("theSweepHelperWorksOnTheFormSample");
        {
            // The helper is idle while nothing is built; prove it on a sample that exists today.
            const auto samples = gallery::componentSamples();
            expect (! samples.empty(), "there is at least one sample");
            const gallery::GalleryEntry* form = nullptr;   // samples are sorted by file name: Form is not always first

            for (const auto& s : samples)
                if (s.title == "Form")
                    form = &s;

            expect (form != nullptr, "there is a Form sample");

            if (form == nullptr)
                return;

            const auto r = gsStream (form->chunks.front());
            expectEquals (r.diagnostics, 0, "the Form sample has no diagnostics");
            expect (r.preferredHeight > 0, "the Form sample's root has a height");
            expect (r.fallbacks.isEmpty(), "no fallback in the Form sample: " + r.fallbacks.joinIntoString (", "));
            expect (r.names.contains ("Form") && r.names.contains ("Slider"), "it found the sample's components");
        }

        beginTest ("formSampleIsTheSampleFormProgram");
        {
            const auto samples = gallery::componentSamples();
            const gallery::GalleryEntry* form = nullptr;

            for (const auto& s : samples)
                if (s.title == "Form")
                    form = &s;

            expect (form != nullptr, "there is a Form sample");

            if (form != nullptr)
                expectEquals (form->chunks.front(), gallery::sampleFormProgram(), "the Form entry is the program the form tests stream");
        }

        beginTest ("factoryCount");
        {
            const auto registry = fmRegistry();
            const auto spec = gsLibrary();
            int count = 0;

            if (const auto* components = spec.getProperty ("components", {}).getDynamicObject())
                for (const auto& p : components->getProperties())
                    if (registry.find (p.name.toString(), spec) != nullptr)
                        ++count;

            expectEquals (count, gsFactoriesExpected, "factories with a real component");
            const auto message = "factories: " + juce::String (count) + " of 82";
            logMessage (message);
        }

        beginTest ("fixtureEntriesCoverAll59");
        {
            const auto entries = gallery::fixtureEntries();
            expectEquals ((int) entries.size(), 59);

            // The embedded copies are the folders on disk: same program, same follow-up edit.
            const juce::File root (OPENUI_FIXTURES_DIR);
            const auto cases = fixtures::discoverCases (root);
            expectEquals ((int) cases.size(), (int) entries.size(), "one entry per fixture folder");

            for (const auto& c : cases)
            {
                const auto title = c.area + "/" + c.name;
                const gallery::GalleryEntry* entry = nullptr;

                for (const auto& e : entries)
                    if (e.title == title)
                        entry = &e;

                expect (entry != nullptr, title + " has an entry");

                if (entry == nullptr)
                    continue;

                juce::String joined;
                for (const auto& chunk : entry->chunks)
                    joined << chunk;

                juce::String expected;
                int expectedChunks = c.validation ? 0 : 1;   // a validation case has no program

                if (c.streaming)
                {
                    const auto chunksVar = juce::JSON::parse (c.dir.getChildFile ("chunks.json"));
                    expectedChunks = 0;

                    if (auto* chunks = chunksVar.getArray())
                    {
                        expectedChunks = chunks->size();

                        for (const auto& chunk : *chunks)
                            expected << chunk.toString();
                    }
                }
                else if (! c.validation)
                {
                    expected = c.dir.getChildFile ("input.oui").loadFileAsString();
                }

                expect (entry->isFixture, title + " is marked a fixture");
                expect (joined == expected, title + ": the program text matches the folder");
                expectEquals (entry->followUpEdit, c.editing ? c.dir.getChildFile ("patch.oui").loadFileAsString() : juce::String(),
                              title + ": the follow-up edit");
                expectEquals ((int) entry->chunks.size(), expectedChunks, title + ": chunk count");
            }
        }
    }
};

static GallerySweepTests gallerySweepTests;
