#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// What the gallery can show (design 6.6): one entry per component sample in apps/gallery/samples/*.oui and one
// per conformance fixture in spec/fixtures/1.0. Both are embedded at build time (the GallerySamples and
// GalleryFixtures binary data targets), so neither needs a file at run time and `spec/` is never copied.

namespace openui::gallery
{
    struct GalleryEntry
    {
        juce::String title;                  // a sample's file stem ("Form"), or a fixture's "area/case"
        bool isFixture = false;
        std::vector<juce::String> chunks;    // streamed in order; a sample is one chunk, the whole program
        juce::String followUpEdit;           // applied as a patch after the stream ends; empty when none
    };

    /** One entry per .oui file in samples/, in file name order. */
    std::vector<GalleryEntry> componentSamples();

    /** One entry per fixture folder (59), in area then case order, replayed the way the fixture runner replays
        it: a streaming case's chunks.json in order, any other case's input.oui as one chunk, then patch.oui as
        the follow-up edit when the case has one. A validation case has no program, so no chunks. */
    std::vector<GalleryEntry> fixtureEntries();

    /** The sample contact form (design 6.13), samples/Form.oui: the program the gallery opens with and the stillness,
        accessibility and gallery tests stream. Written as a model writes it: root and the Form first, their parts
        afterwards, so the controls arrive while the parent already exists. Argument order is the standard library's
        (vendor/openui-react-ui-0.20.3/library.json). */
    juce::String sampleFormProgram();

    /** The Milestone 4 components the gallery sweep checks; each M4 task appends its own. */
    juce::StringArray m4ComponentsBuiltSoFar();
}
