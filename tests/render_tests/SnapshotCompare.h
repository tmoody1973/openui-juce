#pragma once

#include <openui_juce/openui_juce.h>

#include <algorithm>
#include <cstdlib>

// Task 0.3 (MOO-948): compare two snapshots pixel by pixel, with a small per-channel tolerance for anti-aliasing, and a
// fraction of pixels that may still differ. The snapshot tests of Task 6.x reuse it.

namespace openui::tests
{
    struct ImageDiff
    {
        int differing = 0;   // pixels where any channel (alpha included) differs by more than the tolerance
        int total = 0;       // pixels compared; on a size mismatch, the larger image's pixel count
        bool sizeMismatch = false;

        double fraction() const  { return total > 0 ? (double) differing / (double) total : 1.0; }
    };

    inline ImageDiff diffImages (const juce::Image& a, const juce::Image& b, int perChannelTolerance = 2)
    {
        ImageDiff d;

        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
        {
            d.sizeMismatch = true;
            d.total = d.differing = std::max (a.getWidth() * a.getHeight(), b.getWidth() * b.getHeight());
            return d;
        }

        d.total = a.getWidth() * a.getHeight();

        if (d.total == 0)
            return d;

        const juce::Image::BitmapData pa (a, juce::Image::BitmapData::readOnly), pb (b, juce::Image::BitmapData::readOnly);

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
            {
                const auto ca = pa.getPixelColour (x, y), cb = pb.getPixelColour (x, y);
                const bool same = std::abs ((int) ca.getRed() - (int) cb.getRed()) <= perChannelTolerance
                               && std::abs ((int) ca.getGreen() - (int) cb.getGreen()) <= perChannelTolerance
                               && std::abs ((int) ca.getBlue() - (int) cb.getBlue()) <= perChannelTolerance
                               && std::abs ((int) ca.getAlpha() - (int) cb.getAlpha()) <= perChannelTolerance;
                d.differing += same ? 0 : 1;
            }

        return d;
    }

    /** True when the images are the same size and at most `maxFraction` of the pixels differ (0.1% by default). */
    inline bool imagesMatch (const ImageDiff& d, double maxFraction = 0.001)
    {
        return ! d.sizeMismatch && d.total > 0 && (double) d.differing <= maxFraction * (double) d.total;
    }

    /** The first RenderedComponent under `c` that is `c` itself or the content of a Viewport (a Panel's root), or null. */
    inline render::RenderedComponent* snapshotRoot (juce::Component& c)
    {
        if (auto* self = dynamic_cast<render::RenderedComponent*> (&c))
            return self;

        for (auto* child : c.getChildren())
            if (auto* viewport = dynamic_cast<juce::Viewport*> (child))
                return dynamic_cast<render::RenderedComponent*> (viewport->getViewedComponent());

        return nullptr;
    }

    /** Sizes `c` to `width` by its content's preferred height (its own height when it has none), and snapshots it at scale 1.
        The height is asked after the width is set, so a Panel's wrapping text has the width it will be painted at. */
    inline juce::Image renderAt (juce::Component& c, int width)
    {
        c.setSize (width, std::max (1, c.getHeight()));

        if (auto* root = snapshotRoot (c))
            c.setSize (width, std::max (1, root->getPreferredHeight (width)));

        return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    }
}
