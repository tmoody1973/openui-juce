#include "SnapshotSupport.h"
#include "DefaultRun.h"

#include <set>

using namespace openui;

// Milestone 5, Task 4.3 (MOO-952): snapshot baselines. Each of the 82 components with a factory, drawn in each of the three themes
// as a sample at width 600, is compared with tests/snapshots/<light|dark|contrast>/<Component>.png (82 per theme, 246 in all).
// A component with no sample of its own (Series, Slice, Col and the like are data inside a parent) is credited to the first sample
// whose evaluated tree contains it, so its baseline is that sample's picture.
//
//   render_tests --test "Snapshots"                       compares; a missing or different baseline fails
//   OPENUI_RECORD_SNAPSHOTS=1 render_tests --test "Snapshots"   writes the baselines instead, and compares nothing
//
// A mismatch writes the render and a diff count under OPENUI_SNAPSHOT_FAILURES_DIR (in the build folder), never into
// tests/snapshots. The category is "snapshots", so a plain run of the test app skips it.

namespace
{
    constexpr int snComponents = 82;

    /** Every component of the standard library that has a real factory: the names the factory count counts. */
    juce::StringArray snBuiltNames()
    {
        const auto registry = formtest::fmRegistry();
        const auto spec = tests::standardLibrary();
        juce::StringArray built;

        if (const auto* components = spec.getProperty ("components", {}).getDynamicObject())
            for (const auto& p : components->getProperties())
                if (registry.find (p.name.toString(), spec) != nullptr)
                    built.add (p.name.toString());

        built.sort (false);
        return built;
    }

    /** The shot that stands for `name`: the sample titled with it, else the first sample whose tree builds it. */
    const tests::SampleShot* snShotFor (const std::vector<tests::SampleShot>& shots, const juce::String& name)
    {
        for (const auto& shot : shots)
            if (shot.title == name)
                return &shot;

        for (const auto& shot : shots)
            if (shot.names.contains (name))
                return &shot;

        return nullptr;
    }

    juce::File snBaseline (const juce::String& folder, const juce::String& name)
    {
        return juce::File (OPENUI_SNAPSHOTS_DIR).getChildFile (folder).getChildFile (name + ".png");
    }

    juce::File snFailure (const juce::String& folder, const juce::String& name, const juce::String& suffix)
    {
        return juce::File (OPENUI_SNAPSHOT_FAILURES_DIR).getChildFile (folder).getChildFile (name + suffix);
    }
}

struct SnapshotTests : juce::UnitTest
{
    SnapshotTests() : juce::UnitTest ("Snapshots", tests::snapshotsCategory) {}

    void runTest() override
    {
        const bool record = juce::SystemStats::getEnvironmentVariable ("OPENUI_RECORD_SNAPSHOTS", {}) == "1";

        beginTest (record ? "recordBaselines" : "componentsMatchTheirBaselines");

        const auto names = snBuiltNames();
        expectEquals (names.size(), snComponents, "the library has 82 components with a factory");

        std::vector<gallery::GalleryEntry> samples;

        for (const auto& sample : gallery::componentSamples())
            if (! sample.chunks.empty())
                samples.push_back (sample);

        if (! record)
            juce::File (OPENUI_SNAPSHOT_FAILURES_DIR).deleteRecursively();   // only this run's mismatches are left behind

        int recorded = 0;

        for (const auto th : tests::snapshotThemes)
        {
            const auto folder = theme::folderName (th);
            std::vector<tests::SampleShot> shots;

            for (const auto& sample : samples)
            {
                shots.push_back (tests::renderSample (sample, th));
                expect (shots.back().imagesSettled, folder + "/" + sample.title + ": every image settled");
            }

            int matched = 0;
            std::set<const tests::SampleShot*> distinct;

            for (const auto& name : names)
            {
                const auto* shot = snShotFor (shots, name);

                if (shot == nullptr)
                {
                    expect (false, folder + "/" + name + ": no gallery sample builds it");
                    continue;
                }

                const auto baseline = snBaseline (folder, name);
                distinct.insert (shot);

                if (th == tests::snapshotThemes[0] && shot->title != name)
                    logMessage ("snapshots: " + name + " borrows the " + shot->title + " sample");

                if (record)
                {
                    if (tests::isBlank (shot->image))
                        expect (false, "blank picture, not recorded: " + baseline.getFullPathName());
                    else if (tests::writePng (shot->image, baseline))
                        ++recorded;
                    else
                        expect (false, "could not write " + baseline.getFullPathName());

                    continue;
                }

                matched += compare (*shot, baseline, folder, name) ? 1 : 0;
            }

            if (! record)
                logMessage ("snapshots: " + juce::String (matched) + " of " + juce::String (names.size()) + " match (" + folder + "), "
                            + juce::String ((int) distinct.size()) + " distinct pictures");
        }

        if (record)
        {
            expectEquals (recorded, snComponents * (int) tests::snapshotThemes.size(), "82 baselines in each of three themes");
            logMessage ("snapshots: recorded " + juce::String (recorded) + " baselines in " + juce::String (OPENUI_SNAPSHOTS_DIR));
        }
    }

    /** True when `baseline` exists and `shot` matches it; on a mismatch, leaves the render and the counts under the failures folder. */
    bool compare (const tests::SampleShot& shot, const juce::File& baseline, const juce::String& folder, const juce::String& name)
    {
        const auto expected = baseline.existsAsFile() ? juce::ImageFileFormat::loadFrom (baseline) : juce::Image();

        if (! expected.isValid())
        {
            expect (false, "missing baseline: " + baseline.getFullPathName());
            return false;
        }

        const auto diff = tests::diffImages (shot.image, expected);

        if (tests::imagesMatch (diff))
            return true;

        const auto actual = snFailure (folder, name, ".actual.png");
        const auto counts = diff.sizeMismatch
            ? "size " + juce::String (shot.image.getWidth()) + "x" + juce::String (shot.image.getHeight()) + " but the baseline is "
                + juce::String (expected.getWidth()) + "x" + juce::String (expected.getHeight())
            : juce::String (diff.differing) + " of " + juce::String (diff.total) + " pixels differ (" + juce::String (diff.fraction() * 100.0, 3) + "%)";

        tests::writePng (shot.image, actual);
        snFailure (folder, name, ".diff.txt").replaceWithText (folder + "/" + name + ": " + counts + "\nbaseline: " + baseline.getFullPathName() + "\n");
        expect (false, folder + "/" + name + ": " + counts + "; actual render at " + actual.getFullPathName() + ", baseline " + baseline.getFullPathName());
        return false;
    }
};

static SnapshotTests snapshotTests;
