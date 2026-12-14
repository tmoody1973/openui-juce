#pragma once

#include "../theme/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The reference's resting box-shadows as one helper, so the cards (Task 3.6) and the chart tracks and segments (Merge 3) draw the same thing and
// one place can flatten them (Task 4.2 decides: keep the faint shadows or flatten). Read through the theme: `Tokens::shadowScale` multiplies every
// alpha (1 in light and dark, 0 in high contrast, so a flat theme is one token) and `Tokens::dark` picks the dark set.
//
// Source: tools/export-library/node_modules/@openuidev/react-ui/dist/styles/openui-defaults.css, line 1 (the file is minified to one line).
//   --openui-shadow-s: 0 1px 3px -2px (A1), 0 2px 5px -2px (A2)       A1/A2 = .02/.04 light, .06/.10 dark
//   --openui-shadow-m: 0 4px 6px -2px (B1), 0 2px 2px -2px (B2)       B1/B2 = .025/.05 light, .08/.12 dark
// Which set is which is read from the selectors: `:root` holds the light values above, and `@media (prefers-color-scheme: dark)` and
// `:root[data-openui-theme=dark]` hold the dark ones. Not confirmed against a rendered page: how strong these layers look next to a browser is
// unmeasured (charts re-review B-4: the gap may read up to 3x the reference), and whether they stay is Tarik's open shadow call (Task 4.2).
// Each layer is `0 dy blur -2px`: the shape shrunk by 2 px, moved down by dy and blurred; the colour is black, here `Tokens::display`.

namespace openui::render
{
    enum class ShadowSize { small, medium };   // --openui-shadow-s, --openui-shadow-m

    struct RestingShadowLayer { int dy, blur; float light, dark; };

    inline constexpr RestingShadowLayer restingShadowSmall[]  { { 1, 3, 0.02f, 0.06f }, { 2, 5, 0.04f, 0.10f } };
    inline constexpr RestingShadowLayer restingShadowMedium[] { { 4, 6, 0.025f, 0.08f }, { 2, 2, 0.05f, 0.12f } };
    inline constexpr int restingShadowSpread = -2;     // px, from `-2px`
    inline constexpr int restingShadowReach = 12;      // px a shadow can fall outside the shape (4 + 6 + 2, rounded up)

    inline const RestingShadowLayer* restingShadowLayers (ShadowSize size)  { return size == ShadowSize::small ? restingShadowSmall : restingShadowMedium; }
    inline constexpr int restingShadowLayerCount = 2;

    /** The alpha of one layer under `t`: the cited value of the light or dark set, times `shadowScale`. */
    inline float restingShadowAlpha (ShadowSize size, int layer, const theme::Tokens& t)
    {
        const auto& l = restingShadowLayers (size)[layer];
        return t.shadowScale * (t.dark ? l.dark : l.light);
    }

    /** Draws the shadow of `shape` as given (the caller has applied the spread). Nothing when the theme's `shadowScale` is 0. */
    inline void paintRestingShadow (juce::Graphics& g, const juce::Path& shape, ShadowSize size, const theme::Tokens& t)
    {
        if (t.shadowScale <= 0.0f || shape.isEmpty())
            return;

        for (int i = 0; i < restingShadowLayerCount; ++i)
        {
            const auto& l = restingShadowLayers (size)[i];
            juce::DropShadow (t.display.withAlpha (restingShadowAlpha (size, i, t)), l.blur, { 0, l.dy }).drawForPath (g, shape);
        }
    }

    /** A rounded box: applies the -2 px spread. */
    inline void paintRestingShadow (juce::Graphics& g, juce::Rectangle<float> box, float corner, ShadowSize size, const theme::Tokens& t)
    {
        juce::Path shape;
        shape.addRoundedRectangle (box.expanded ((float) restingShadowSpread), corner);
        paintRestingShadow (g, shape, size, t);
    }
}
