#include "FormTestHarness.h"

#include <atomic>

using namespace openui;
using namespace openui::formtest;

// Milestone 4, task 10: Image, ImageBlock, ImageGallery, ImageText, ImageTextLarge. Reference behaviour:
// docs/plans/research/m4-reference-behaviour.md sections 17-21; design 6.4. Every Panel here gets a fake fetcher.

namespace
{
    bool imShows (FmHarness& h, const char* address)
    {
        auto* shown = dynamic_cast<render::ImageShown*> (h.at (address));
        return shown != nullptr && shown->showsImage();
    }

    /** A fetcher that records every URL it is asked for and serves a small PNG. */
    struct ImRecorder
    {
        juce::CriticalSection lock;
        juce::StringArray urls;

        render::ImageLoader::Fetch fn()
        {
            return [this, png = fmPng()] (const juce::URL& url)
            {
                const juce::ScopedLock sl (lock);
                urls.add (url.toString (true));
                return std::optional<juce::MemoryBlock> (png);
            };
        }

        juce::StringArray seen()
        {
            const juce::ScopedLock sl (lock);
            return urls;
        }
    };

    /** Streams `program` one character at a time, with a reconcile after each, then ends the stream. */
    void imStream (render::Panel& panel, const juce::String& program)
    {
        for (int i = 0; i < program.length(); ++i)
        {
            panel.push (program.substring (i, i + 1));
            panel.flushForTesting();
        }

        panel.end();
        panel.flushForTesting();
    }

    render::ImageGalleryView* imGallery (FmHarness& h)  { return dynamic_cast<render::ImageGalleryView*> (h.at ("gal")); }

    const char* const imGalleryProgram = "root = Stack([gal])\n"
                                         "gal = ImageGallery([{src: \"https://a.b/1.png\", alt: \"One\"}, "
                                         "{src: \"https://a.b/2.png\"}, {src: \"https://a.b/3.png\", alt: \"Three\", details: \"ignored\"}])\n";
}

struct ImageTests : juce::UnitTest
{
    ImageTests() : juce::UnitTest ("Images", "render") {}

    void runTest() override
    {
        beginTest ("imageShowsPlaceholderThenImage");
        {
            juce::WaitableEvent gate (true);
            FmHarness h;
            h.panel.setImageFetcher ([&gate, png = fmPng()] (const juce::URL&)
            {
                gate.wait (10000);
                return std::optional<juce::MemoryBlock> (png);
            });
            h.load ("root = Stack([img])\nimg = Image(\"A photo\", \"https://a.b/p.png\")\n");
            auto* img = h.at ("img");
            expect (img != nullptr && ! imShows (h, "img"), "the placeholder while loading");

            if (img == nullptr)
                return;

            expectEquals (img->getPreferredHeight (300), 200, "a 3:2 box");
            expectEquals (img->getTitle(), juce::String ("A photo"), "the accessible title is the alt");
            gate.signal();
            expect (fmWaitFor ([&] { return imShows (h, "img"); }), "then the image");
            expectEquals (img->getPreferredHeight (300), 200, "the same box");
        }

        beginTest ("imageKeepsItsBoxOnFailure");
        {
            FmHarness h;
            h.panel.setImageFetcher ([] (const juce::URL&) { return std::optional<juce::MemoryBlock>(); });
            h.load ("root = Stack([img])\nimg = Image(\"Missing\", \"https://a.b/gone.png\")\n");
            fmPump (100);
            expect (! imShows (h, "img"), "the placeholder");
            expectEquals (h.at ("img")->getPreferredHeight (300), 200, "still a 3:2 box");
        }

        beginTest ("imageBlockHiddenWithoutSrc");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load ("root = Stack([blk, ok, bad])\nblk = ImageBlock(\"\")\n"
                    "ok = ImageBlock(\"https://a.b/ok.png\", \"Fine\")\nbad = ImageBlock(\"http://a.b/plain.png\")\n");
            expectEquals (h.at ("blk")->getPreferredHeight (400), 0, "no src: nothing");
            expect (fmWaitFor ([&] { return imShows (h, "ok"); }), "an https src loads");
            expectEquals (h.at ("ok")->getPreferredHeight (400), 240, "240 px tall");
            expect (! h.at ("bad")->isVisible(), "a failed image block hides");
            expect (! imShows (h, "bad"), "and shows no image");
        }

        beginTest ("galleryClickOpensPreview");
        {
            FmHarness h (true);
            h.panel.setImageFetcher (fmCannedImages());
            h.load (imGalleryProgram);
            auto* g = imGallery (h);
            expect (g != nullptr && g->tileCount() == 3, "three tiles");

            if (g == nullptr || g->tile (1) == nullptr)
                return;

            expect (h.at ("gal")->getPreferredHeight (400) > 0, "the grid has a height");
            expectEquals (g->tile (0)->getTitle(), juce::String ("One"), "a tile's accessible title is its alt");
            expectEquals (g->tile (1)->getTitle(), juce::String ("Gallery image 2"), "without one, its place");
            expect (g->showAllButton() == nullptr || ! g->showAllButton()->isVisible(), "no Show All for 3 images");
            expect (! g->previewOpen(), "closed at first");
            g->tile (1)->triggerClick();
            fmPump();
            expect (g->previewOpen() && g->previewIndex() == 1, "a click on the second tile opens it");
            expect (h.panel.overlay().isShowing (g->previewContent()), "in the Panel's overlay");
            expect (fmWaitFor ([&] { return g->previewShowsImage(); }), "the preview shows the image");

            g->previewButton (true).triggerClick();
            fmPump();
            expectEquals (g->previewIndex(), 2, "next");
            expect (! g->previewButton (true).isEnabled(), "no next after the last");
            g->previewButton (false).triggerClick();
            g->previewButton (false).triggerClick();
            fmPump();
            expectEquals (g->previewIndex(), 0, "previous, twice");

            h.panel.overlay().dismiss();   // as Escape or a backdrop click
            fmPump();
            expect (! g->previewOpen() && ! h.panel.overlay().isShowing (g->previewContent()), "closed");
        }

        beginTest ("galleryShowAllAfterFive");
        {
            FmHarness h (true);
            h.panel.setImageFetcher (fmCannedImages());
            juce::String images;

            for (int i = 1; i <= 7; ++i)
                images << (i > 1 ? ", " : "") << "{src: \"https://a.b/" << i << ".png\"}";

            h.load ("root = Stack([gal])\ngal = ImageGallery([" + images + "])\n");
            auto* g = imGallery (h);
            expect (g != nullptr && g->tileCount() == 5, "at most 5 tiles");

            if (g == nullptr || g->showAllButton() == nullptr)
                return;

            expect (g->showAllButton()->isVisible(), "Show All");
            g->showAllButton()->triggerClick();
            fmPump();
            expect (g->previewOpen() && g->previewIndex() == 0, "Show All opens the preview at the first image");
            h.panel.overlay().dismiss();
        }

        beginTest ("galleryEmptyRendersNothing");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load ("root = Stack([gal])\ngal = ImageGallery([])\n");
            auto* g = imGallery (h);
            expect (g != nullptr && g->tileCount() == 0, "no tiles");
            expectEquals (h.at ("gal")->getPreferredHeight (400), 0, "no height");
        }

        beginTest ("imageTextAltFallsBackToTitle");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load ("root = Stack([a, b, c])\n"
                    "a = ImageText(\"https://a.b/a.png\", null, \"Ada Lovelace\", \"Analyst\")\n"
                    "b = ImageText(\"https://a.b/b.png\", \"Portrait\", \"Grace Hopper\")\n"
                    "c = ImageTextLarge(\"https://a.b/c.png\", null, \"Banner\", \"Below the image\", false)\n");
            expectEquals (h.at ("a")->getTitle(), juce::String ("Ada Lovelace"), "no alt: the title");
            expectEquals (h.at ("b")->getTitle(), juce::String ("Portrait"), "the alt");
            expectEquals (h.at ("c")->getTitle(), juce::String ("Banner"), "no alt: the title");
            expect (fmWaitFor ([&] { return imShows (h, "a") && imShows (h, "b") && imShows (h, "c"); }), "all three load");
            expect (h.at ("c")->getPreferredHeight (400) > 180, "the 180 px banner, then the text");
        }

        beginTest ("failureAddsNoDiagnostic");
        {
            FmHarness h;
            std::atomic<int> calls { 0 };
            h.panel.setImageFetcher ([&calls] (const juce::URL&)
            {
                ++calls;
                return std::optional<juce::MemoryBlock> (juce::MemoryBlock ("<html></html>", 13));
            });
            h.load ("root = Stack([i, blk, gal, t, tl, plain])\n"
                    "i = Image(\"Alt\", \"https://a.b/i.png\")\n"
                    "blk = ImageBlock(\"https://a.b/blk.png\")\n"
                    "gal = ImageGallery([{src: \"https://a.b/g.png\"}])\n"
                    "t = ImageText(\"https://a.b/t.png\", null, \"Title\")\n"
                    "tl = ImageTextLarge(\"https://a.b/tl.png\", null, \"Banner\")\n"
                    "plain = Image(\"Plain\", \"http://a.b/plain.png\")\n");
            expect (fmWaitFor ([&] { return calls.load() == 5; }), "five https images fetched, the http one never");
            fmPump (100);
            h.panel.flushForTesting();
            expect (h.panel.diagnostics().empty(), "no diagnostic: " + juce::String ((int) h.panel.diagnostics().size()));
            expect (! imShows (h, "i") && ! imShows (h, "t") && ! imShows (h, "tl") && ! imShows (h, "plain"), "placeholders");
        }

        // Fix round 1: a URL still being written is never fetched; only the URL as finally written is, once.
        beginTest ("streamedImageFetchesOnlyTheFinalUrl");
        {
            ImRecorder recorder;   // first: it outlives the Panel that reports to it (ledger 205)
            FmHarness h;
            h.panel.setImageFetcher (recorder.fn());
            imStream (h.panel, "root = Stack([img])\nimg = Image(\"A photo\", \"https://upload.example.org/a/b/photo.png\")\n");
            expect (fmWaitFor ([&] { return imShows (h, "img"); }), "the image arrives");
            fmPump (100);
            const auto seen = recorder.seen();
            expectEquals (seen.size(), 1, "one fetch: " + seen.joinIntoString (" | "));
            expectEquals (seen[0], juce::String ("https://upload.example.org/a/b/photo.png"), "for the URL as finally written");
        }

        beginTest ("streamedSrcFromAnotherStatementFetchesOnce");
        {
            ImRecorder recorder;   // first: it outlives the Panel that reports to it (ledger 205)
            FmHarness h;
            h.panel.setImageFetcher (recorder.fn());
            imStream (h.panel, "root = Stack([img])\nimg = Image(\"A photo\", u)\nu = \"https://upload.example.org/a/b/photo.png\"\n");
            expect (fmWaitFor ([&] { return imShows (h, "img"); }), "the image arrives");
            fmPump (100);
            const auto seen = recorder.seen();
            expectEquals (seen.size(), 1, "one fetch: " + seen.joinIntoString (" | "));
            expectEquals (seen[0], juce::String ("https://upload.example.org/a/b/photo.png"), "for the URL as finally written");
        }

        beginTest ("streamedGalleryFetchesEachFinalUrlOnce");
        {
            ImRecorder recorder;   // first: it outlives the Panel that reports to it (ledger 205)
            FmHarness h;
            h.panel.setImageFetcher (recorder.fn());
            imStream (h.panel, "root = Stack([gal])\ngal = ImageGallery([{src: \"https://img.example.org/one.png\", alt: \"One\"}, "
                               "{src: \"https://img.example.org/two.png\"}, {src: \"https://img.example.org/three.png\"}])\n");
            auto* g = imGallery (h);
            expect (g != nullptr && g->tileCount() == 3, "three tiles");
            expect (fmWaitFor ([&] { return recorder.seen().size() >= 3; }), "the three images are asked for");
            fmPump (100);
            auto seen = recorder.seen();
            seen.sort (false);
            expectEquals (seen.joinIntoString (" | "), juce::String ("https://img.example.org/one.png | https://img.example.org/three.png | "
                                                                     "https://img.example.org/two.png"),
                          "each final URL once, nothing else");
        }

        beginTest ("webImagesOffShowsPlaceholders");
        {
            FmHarness h;
            std::atomic<int> calls { 0 };
            h.panel.setImageFetcher ([&calls] (const juce::URL&) { ++calls; return std::optional<juce::MemoryBlock> (fmPng()); });
            h.panel.setWebImagesEnabled (false);
            h.load ("root = Stack([img])\nimg = Image(\"A photo\", \"https://a.b/p.png\")\n");
            fmPump (100);
            expect (! imShows (h, "img"), "the placeholder");
            expectEquals (calls.load(), 0, "nothing fetched");
        }
    }
};

static ImageTests imageTests;
