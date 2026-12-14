#include "GalleryCatalog.h"
#include "SwatchSheet.h"
#include "FormTestHarness.h"
#include "SnapshotCompare.h"
#include "DefaultRun.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 5, Task 4.2 (MOO-952): the contact sheet. Every gallery sample drawn in each of the three themes, as PNG files a
// person looks at to approve the theme tokens (design 8.4). It writes only when OPENUI_CONTACT_SHEET_DIR names a folder, and
// its category is "snapshots", so a plain run of the test app skips it; `render_tests --test "Contact sheet"` runs it.
//
//   <dir>/<theme>/<Sample>.png   one sample at width 600, as tall as it lays out
//   <dir>/<theme>-grid.png       every sample of that theme, scaled to half, four to a row
//   <dir>/<theme>-swatches.png   that theme's column of the swatch sheet
//   <dir>/contact-sheet.png      one column per theme, one row per sample
//
// The PNGs are never committed (build/ is git-ignored).

namespace
{
    constexpr std::array<theme::Theme, 3> csThemes { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };
    constexpr int csSampleWidth = 600, csMargin = 12, csLabelHeight = 20, csGridColumns = 4, csGridCellWidth = csSampleWidth / 2;

    struct CsShot
    {
        juce::String title;
        juce::Image image;   // opaque: the sample painted over its theme's ground
        bool imagesSettled = false;
    };

    bool csBlank (const juce::Image& image)
    {
        if (! image.isValid() || image.getWidth() <= 0 || image.getHeight() <= 0)
            return true;

        const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readOnly);
        const auto first = pixels.getPixelColour (0, 0);

        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (pixels.getPixelColour (x, y) != first)
                    return false;

        return true;
    }

    /** One sample loaded into a fresh Panel in `th`, images settled, snapshotted 600 wide over the theme's ground. */
    CsShot csRender (const gallery::GalleryEntry& sample, theme::Theme th)
    {
        FmHarness h;
        h.panel.setTheme (th);
        h.panel.setImageFetcher (fmCannedImages());   // no network: a small PNG for every image URL
        h.panel.setSize (csSampleWidth, 1200);
        h.panel.setVisible (true);
        h.panel.push (sample.chunks.front());
        h.panel.end();
        h.panel.flushForTesting();

        CsShot shot;
        shot.title = sample.title;
        shot.imagesSettled = fmWaitFor ([&h] { return h.panel.pendingImagesForTesting() == 0; });
        fmPump (60);   // the decoded images' posted callbacks, which re-measure
        h.panel.flushForTesting();

        const auto raw = tests::renderAt (h.panel, csSampleWidth);
        shot.image = juce::Image (juce::Image::RGB, raw.getWidth(), raw.getHeight(), true);
        juce::Graphics g (shot.image);
        g.fillAll (theme::tokensFor (th).ground);
        g.drawImageAt (raw, 0, 0);
        return shot;
    }

    void csLabel (juce::Graphics& g, theme::Theme th, juce::Rectangle<int> strip, const juce::String& text)
    {
        const auto& t = theme::tokensFor (th);
        g.setColour (t.panel);
        g.fillRect (strip);
        g.setColour (t.ink);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (text, strip.reduced (6, 0), juce::Justification::centredLeft, true);
    }

    /** Every shot of one theme scaled to half, four to a row, each under its name. */
    juce::Image csGrid (theme::Theme th, const std::vector<CsShot>& shots)
    {
        std::vector<int> rowHeights;

        for (size_t i = 0; i < shots.size(); i += (size_t) csGridColumns)
        {
            int tallest = 0;

            for (size_t j = i; j < std::min (shots.size(), i + (size_t) csGridColumns); ++j)
                tallest = std::max (tallest, shots[j].image.getHeight() / 2);

            rowHeights.push_back (csLabelHeight + tallest);
        }

        int height = csMargin;

        for (const auto h : rowHeights)
            height += h + csMargin;

        const int width = csMargin + csGridColumns * (csGridCellWidth + csMargin);
        juce::Image sheet (juce::Image::RGB, width, height, true);
        juce::Graphics g (sheet);
        g.fillAll (theme::tokensFor (th).ground);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        int y = csMargin;

        for (size_t row = 0; row < rowHeights.size(); ++row)
        {
            for (size_t col = 0; col < (size_t) csGridColumns; ++col)
            {
                const auto index = row * (size_t) csGridColumns + col;

                if (index >= shots.size())
                    break;

                const int x = csMargin + (int) col * (csGridCellWidth + csMargin);
                const auto& shot = shots[index];
                csLabel (g, th, { x, y, csGridCellWidth, csLabelHeight }, shot.title);
                g.drawImage (shot.image, x, y + csLabelHeight, csGridCellWidth, shot.image.getHeight() / 2,
                             0, 0, shot.image.getWidth(), shot.image.getHeight());
            }

            y += rowHeights[row] + csMargin;
        }

        return sheet;
    }

    /** One column per theme, one row per sample; a row is as tall as its tallest cell. */
    juce::Image csCombined (const std::array<std::vector<CsShot>, 3>& perTheme)
    {
        const size_t rows = perTheme[0].size();
        std::vector<int> rowHeights;
        int height = csMargin + csLabelHeight + csMargin;   // the theme names across the top

        for (size_t r = 0; r < rows; ++r)
        {
            int tallest = 0;

            for (const auto& column : perTheme)
                tallest = std::max (tallest, column[r].image.getHeight());

            rowHeights.push_back (tallest);
            height += csLabelHeight + tallest + csMargin;
        }

        const int width = csMargin + 3 * (csSampleWidth + csMargin);
        juce::Image sheet (juce::Image::RGB, width, height, true);
        juce::Graphics g (sheet);
        g.fillAll (theme::tokensFor (theme::Theme::dark).ground);

        for (size_t c = 0; c < 3; ++c)
            csLabel (g, csThemes[c], { csMargin + (int) c * (csSampleWidth + csMargin), csMargin, csSampleWidth, csLabelHeight },
                     theme::folderName (csThemes[c]));

        int y = csMargin + csLabelHeight + csMargin;

        for (size_t r = 0; r < rows; ++r)
        {
            for (size_t c = 0; c < 3; ++c)
            {
                const int x = csMargin + (int) c * (csSampleWidth + csMargin);
                const auto& shot = perTheme[c][r];
                csLabel (g, csThemes[c], { x, y, csSampleWidth, csLabelHeight }, shot.title);
                g.setColour (theme::tokensFor (csThemes[c]).ground);
                g.fillRect (x, y + csLabelHeight, csSampleWidth, rowHeights[r]);   // a short cell sits on its own theme's ground
                g.drawImageAt (shot.image, x, y + csLabelHeight);
            }

            y += csLabelHeight + rowHeights[r] + csMargin;
        }

        return sheet;
    }

    bool csWritePng (const juce::Image& image, const juce::File& file)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();   // a FileOutputStream appends to an existing file
        auto stream = file.createOutputStream();

        if (stream == nullptr || ! stream->openedOk())
            return false;

        juce::PNGImageFormat png;
        const bool ok = png.writeImageToStream (image, *stream);
        stream->flush();
        return ok;
    }
}

struct ContactSheetTests : juce::UnitTest
{
    ContactSheetTests() : juce::UnitTest ("Contact sheet", tests::snapshotsCategory) {}

    void runTest() override
    {
        beginTest ("contactSheetWritesEveryComponentInEveryTheme");

        const auto dir = juce::SystemStats::getEnvironmentVariable ("OPENUI_CONTACT_SHEET_DIR", {});

        if (dir.isEmpty())
        {
            logMessage ("OPENUI_CONTACT_SHEET_DIR is not set: the contact sheet wrote nothing");
            return;
        }

        const auto root = juce::File::getCurrentWorkingDirectory().getChildFile (dir);
        expect (root.createDirectory().wasOk(), "the folder " + root.getFullPathName() + " exists");

        std::vector<gallery::GalleryEntry> samples;

        for (const auto& sample : gallery::componentSamples())
            if (! sample.chunks.empty())
                samples.push_back (sample);

        std::array<std::vector<CsShot>, 3> perTheme;
        std::vector<juce::File> written;
        juce::StringArray problems;

        const auto write = [&] (const juce::Image& image, const juce::File& file)
        {
            if (! csWritePng (image, file))
                problems.add ("could not write " + file.getFullPathName());
            else if (csBlank (image))
                problems.add ("blank picture: " + file.getFullPathName());
            else
                written.push_back (file);
        };

        for (size_t t = 0; t < 3; ++t)
        {
            const auto folder = theme::folderName (csThemes[t]);

            for (const auto& sample : samples)
            {
                auto shot = csRender (sample, csThemes[t]);
                expect (shot.imagesSettled, folder + "/" + sample.title + ": every image settled");
                write (shot.image, root.getChildFile (folder).getChildFile (juce::File::createLegalFileName (sample.title) + ".png"));
                perTheme[t].push_back (std::move (shot));
            }

            write (csGrid (csThemes[t], perTheme[t]), root.getChildFile (folder + "-grid.png"));
        }

        {
            gallery::SwatchSheet sheet;
            const auto picture = sheet.createComponentSnapshot (sheet.getLocalBounds(), false, 1.0f);

            for (int i = 0; i < 3; ++i)
                write (picture.getClippedImage (sheet.columnBounds (i)), root.getChildFile (theme::folderName (csThemes[(size_t) i]) + "-swatches.png"));
        }

        write (csCombined (perTheme), root.getChildFile ("contact-sheet.png"));

        const int expected = (int) samples.size() * 3 + 3 /* grids */ + 3 /* swatches */ + 1 /* combined */;
        expectEquals ((int) written.size(), expected, "samples x 3 themes, plus 3 grids, 3 swatch columns and the combined sheet");
        expect (problems.isEmpty(), problems.joinIntoString ("; "));

        for (const auto& file : written)
            expect (file.existsAsFile() && file.getSize() > 0, file.getFullPathName() + " is a non-empty file");

        logMessage ("contact sheet: " + juce::String ((int) written.size()) + " PNGs in " + root.getFullPathName());
    }
};

static ContactSheetTests contactSheetTests;
