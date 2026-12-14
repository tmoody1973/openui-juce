#pragma once

#include "GalleryCatalog.h"
#include "FormTestHarness.h"
#include "SnapshotCompare.h"

#include <array>

// Shared by the contact sheet (Task 4.2) and the snapshot baselines (Task 4.3, MOO-952): one gallery sample drawn in one theme
// the way a person approved it, plus the walk that lists which components its evaluated tree builds.

namespace openui::tests
{
    inline constexpr std::array<theme::Theme, 3> snapshotThemes { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };
    inline constexpr int snapshotWidth = 600;

    /** The standard library's spec, parsed from the embedded copy. */
    inline juce::var standardLibrary()
    {
        return juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));
    }

    /** Every component type found in an evaluated tree, once each. */
    inline void collectComponentNames (const juce::var& v, juce::StringArray& out)
    {
        if (const auto* c = lang::asComponent (v))
        {
            out.addIfNotAlreadyThere (c->type);

            for (const auto& p : c->getProperties())
                collectComponentNames (p.value, out);
        }
        else if (const auto* items = v.getArray())
        {
            for (const auto& item : *items)
                collectComponentNames (item, out);
        }
        else if (const auto* object = v.getDynamicObject())
        {
            for (const auto& p : object->getProperties())
                collectComponentNames (p.value, out);
        }
    }

    struct SampleShot
    {
        juce::String title;
        juce::Image image;             // opaque: the sample painted over its theme's ground
        bool imagesSettled = false;
        juce::StringArray names;       // the component types its evaluated tree contains
    };

    /** One sample loaded into a fresh Panel in `th`, images settled, snapshotted `snapshotWidth` wide over the theme's ground. */
    inline SampleShot renderSample (const gallery::GalleryEntry& sample, theme::Theme th)
    {
        formtest::FmHarness h;
        h.panel.setTheme (th);
        h.panel.setImageFetcher (formtest::fmCannedImages());   // no network: a small PNG for every image URL
        h.panel.setSize (snapshotWidth, 1200);
        h.panel.setVisible (true);
        h.panel.push (sample.chunks.front());
        h.panel.end();
        h.panel.flushForTesting();

        SampleShot shot;
        shot.title = sample.title;
        shot.imagesSettled = formtest::fmWaitFor ([&h] { return h.panel.pendingImagesForTesting() == 0; });
        formtest::fmPump (60);   // the decoded images' posted callbacks, which re-measure
        h.panel.flushForTesting();

        collectComponentNames (h.panel.runtime().current().root, shot.names);

        const auto raw = renderAt (h.panel, snapshotWidth);
        shot.image = juce::Image (juce::Image::RGB, raw.getWidth(), raw.getHeight(), true);
        juce::Graphics g (shot.image);
        g.fillAll (theme::tokensFor (th).ground);
        g.drawImageAt (raw, 0, 0);
        return shot;
    }

    /** Writes `image` as a PNG, replacing any file already there (a FileOutputStream appends). */
    inline bool writePng (const juce::Image& image, const juce::File& file)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        auto stream = file.createOutputStream();

        if (stream == nullptr || ! stream->openedOk())
            return false;

        juce::PNGImageFormat png;
        const bool ok = png.writeImageToStream (image, *stream);
        stream->flush();
        return ok;
    }

    /** True when the image is invalid or every pixel is the same colour: nothing was drawn. */
    inline bool isBlank (const juce::Image& image)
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
}
