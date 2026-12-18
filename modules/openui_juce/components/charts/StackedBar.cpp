#include "RoundCharts.h"
#include "ChartFrameParts.h"
#include "../RestingShadow.h"

// SingleStackedBarChart (task 1.5, MOO-949). Part of the round charts unity unit: RoundCharts.cpp is included first and
// supplies the helpers (rnd*) and the frameparts using-directive. Rulings R-C19 to R-C24, docs/plans/m5-rulings-charts.md.
namespace openui::render::charts
{
    //==================================================================================================================
    // SingleStackedBarChart

    SingleStackedBarChart::SingleStackedBarChart() : SliceFrame (false)
    {
        legendStyle = LegendStyle::row;   // legendVariant "default" (genui-lib/Charts/SingleStackedBarChart.ts)
        legendToggles = false;            // SegmentedBar.tsx:28-29: hover highlight only
        legendSeparator = true;           // :228-240: a Separator above the default legend
        paletteInOrder = true;            // :65-68: ramp[index % ramp.length], by input order
        setRequestedHeight ((int) trackHeight);
    }

    juce::Rectangle<float> SingleStackedBarChart::trackBounds() const
    {
        const auto chart = chartRectOf (plotBounds());
        return { chart.getX(), chart.getY(), chart.getWidth(), trackHeight };
    }

    namespace
    {
        /** The widths CSS flex gives a row of items whose inline width is a percentage (their basis), flex-shrink 1 and min-width `minWidth`
            (css-flexbox-1 9.7). Shrinking is in proportion to the basis; an item that would end under the minimum is frozen at it and the
            free space is shared again among the rest, until none is left to freeze. Items never grow (flex-grow 0). */
        std::vector<float> rndFlexWidths (const std::vector<float>& basis, float content, float gaps, float minWidth)
        {
            std::vector<float> size (basis.size());
            std::vector<bool> frozen (basis.size(), false);

            for (size_t round = 0; round <= basis.size(); ++round)
            {
                float taken = gaps, unfrozenBasis = 0.0f;

                for (size_t i = 0; i < basis.size(); ++i)
                {
                    taken += frozen[i] ? size[i] : basis[i];
                    unfrozenBasis += frozen[i] ? 0.0f : basis[i];
                }

                const auto shrink = std::min (0.0f, content - taken);   // negative free space only: items do not grow
                bool froze = false;

                for (size_t i = 0; i < basis.size(); ++i)
                {
                    if (frozen[i])
                        continue;

                    size[i] = basis[i] + (unfrozenBasis > 0.0f ? shrink * basis[i] / unfrozenBasis : 0.0f);

                    if (size[i] < minWidth)   // a min violation: freeze it at the minimum
                    {
                        size[i] = minWidth;
                        frozen[i] = true;
                        froze = true;
                    }
                }

                if (! froze)
                    break;
            }

            return size;
        }
    }

    const SingleStackedBarChart::SegmentLayout& SingleStackedBarChart::segmentLayout() const
    {
        const auto track = trackBounds();

        // valid until the width, the data, the hidden set or the theme change (stateChanged, update, resized, dropThemeCaches): checking
        // the total here would sum every row on every call
        if (layout.valid && juce::exactlyEqual (layout.width, track.getWidth()) && layout.boxes.size() == slices().size())
            return layout;

        ++layoutCount;
        const auto total = visibleTotal();
        const auto& k = theme::themeOf (*this);
        std::vector<float> basis;
        std::vector<int> owner;   // the slice each basis belongs to; a segment with no data is not rendered (SegmentedBar.tsx:183), so it has no gap either
        const auto content = std::max (0.0f, track.getWidth() - 2.0f * padding);

        for (int i = 0; i < (int) slices().size(); ++i)
            if (slices()[(size_t) i].raw)
            {
                const auto share = total > 0.0 ? (float) (std::max (0.0, slices()[(size_t) i].value) / total) : 0.0f;   // segmentedBarGeometry.ts:25-28
                basis.push_back (share * content);   // the inline `width: share%` of the content box
                owner.push_back (i);
            }

        layout.boxes.assign (slices().size(), {});
        const auto widths = rndFlexWidths (basis, content, (float) std::max (0, (int) basis.size() - 1) * gap, minSegmentWidth);
        float x = track.getX() + padding;

        for (size_t i = 0; i < owner.size(); ++i)
        {
            layout.boxes[(size_t) owner[i]] = { x, track.getY() + padding, widths[i], track.getHeight() - 2.0f * padding };
            x += widths[i] + gap;
        }

        layout.first = layout.last = -1;

        for (int i = 0; i < (int) layout.boxes.size(); ++i)
            if (! layout.boxes[(size_t) i].isEmpty())
            {
                layout.first = layout.first < 0 ? i : layout.first;
                layout.last = i;
            }

        // radius-xs on the outer corners of the first and last segment only (:first-child, :last-child)
        layout.fills.assign (layout.boxes.size(), {});
        layout.shadows.assign (layout.boxes.size(), {});

        for (int i = layout.first; i >= 0 && i <= layout.last; ++i)
        {
            const auto box = layout.boxes[(size_t) i];

            if (box.isEmpty())
                continue;

            const bool tl = i == layout.first, tr = i == layout.last;
            layout.fills[(size_t) i].addRoundedRectangle (box.getX(), box.getY(), box.getWidth(), box.getHeight(), k.radiusSmall, k.radiusSmall, tl, tr, tl, tr);
            const auto cast = box.expanded ((float) restingShadowSpread);   // the shadow's -2 px spread

            if (! cast.isEmpty())
                layout.shadows[(size_t) i].addRoundedRectangle (cast.getX(), cast.getY(), cast.getWidth(), cast.getHeight(), k.radiusSmall, k.radiusSmall, tl, tr, tl, tr);
        }

        layout.valid = true;
        layout.width = track.getWidth();
        return layout;
    }

    juce::Rectangle<float> SingleStackedBarChart::segmentBounds (int entry) const
    {
        const auto& boxes = segmentLayout().boxes;
        return entry >= 0 && entry < (int) boxes.size() ? boxes[(size_t) entry] : juce::Rectangle<float>();
    }

    void SingleStackedBarChart::update (const ComponentProps& p, const RenderContext& ctx)
    {
        layout.valid = false;   // new data
        SliceFrame::update (p, ctx);
    }

    void SingleStackedBarChart::resized()
    {
        SliceFrame::resized();
        layout.valid = false;   // a new size
    }

    void SingleStackedBarChart::dropThemeCaches()
    {
        layout.valid = false;   // the outlines carry the theme's corner radii
    }

    juce::Rectangle<float> SingleStackedBarChart::segmentLineBounds (int entry) const
    {
        const auto box = segmentBounds (entry);

        if (box.isEmpty())
            return {};

        // snapped to a pixel row, as the browser does
        return { box.getX() + lineInset, std::round (box.getCentreY() - lineHeight / 2.0f),
                 std::max (minSegmentWidth, box.getWidth() - 2.0f * lineInset), lineHeight };
    }

    float SingleStackedBarChart::opacityOf (int entry) const  { return rndOpacity (hoverTarget(), entry, dimmedOpacity); }

    juce::String SingleStackedBarChart::percentageText (int entry) const
    {
        if (entry < 0 || entry >= (int) slices().size())
            return {};

        const auto total = visibleTotal();
        return juce::String (total > 0.0 ? std::max (0.0, slices()[(size_t) entry].value) / total * 100.0 : 0.0, 1) + "%";
    }

    void SingleStackedBarChart::paintPlot (juce::Graphics& g, juce::Rectangle<float>)
    {
        const auto& k = theme::themeOf (*this);
        const auto& cached = segmentLayout();   // the boxes and outlines, found once per layout, not per paint
        juce::Path shape;
        shape.addRoundedRectangle (trackBounds(), k.radiusMedium);   // radius-s, R-C25

        // segmentedBar.css: the track and every segment carry --openui-shadow-s. High contrast draws none (Tokens::shadowScale 0).
        paintRestingShadow (g, trackBounds(), k.radiusMedium, ShadowSize::small, k);
        g.setColour (k.ground);                                      // --openui-background, R-C25
        g.fillPath (shape);

        juce::Graphics::ScopedSaveState clipped (g);
        g.reduceClipRegion (shape);   // .openui-segmented-bar { overflow: hidden }, which clips the segment shadows too

        // One combined path for the segments at full strength and one for the dimmed: two blurs each, not two per segment. A dimmed
        // segment's shadow is scaled by its opacity, as a layer would have faded it.
        juce::Path solid, faded;

        for (int i = cached.first; i >= 0 && i <= cached.last; ++i)
            if (! cached.shadows[(size_t) i].isEmpty())
                (opacityOf (i) < 1.0f ? faded : solid).addPath (cached.shadows[(size_t) i]);

        paintRestingShadow (g, solid, ShadowSize::small, k);

        if (! faded.isEmpty())
        {
            auto dimmedTokens = k;
            dimmedTokens.shadowScale *= dimmedOpacity;
            paintRestingShadow (g, faded, ShadowSize::small, dimmedTokens);
        }

        const auto drawSegment = [&] (int i, float alpha)
        {
            const auto& segment = cached.fills[(size_t) i];
            fillSeries (g, segment, i, 1.0f, alpha);
            juce::Graphics::ScopedSaveState state (g);   // the segment is overflow: hidden
            g.reduceClipRegion (segment);
            g.setColour (k.link.withAlpha ((k.dark ? lineAlphaDark : lineAlphaLight) * alpha));   // --openui-border-accent-emphasis, R-C25
            g.fillRect (segmentLineBounds (i));
        };

        // A dimmed segment is drawn through its colour alpha (the segments do not overlap, R-C32) except where it carries a pattern
        // (high contrast only): a pattern drawn over its own fill at alpha squares its contrast, so those share one layer (N-1).
        const auto patternedDimmed = [&] (int i) { return k.highContrast && opacityOf (i) < 1.0f && ! markIsPlain (i); };
        bool anyLayered = false;

        for (int i = cached.first; i >= 0 && i <= cached.last; ++i)
            anyLayered = anyLayered || (! cached.fills[(size_t) i].isEmpty() && patternedDimmed (i));

        if (anyLayered)
        {
            g.beginTransparencyLayer (dimmedOpacity);

            for (int i = cached.first; i <= cached.last; ++i)
                if (! cached.fills[(size_t) i].isEmpty() && patternedDimmed (i))
                    drawSegment (i, 1.0f);

            g.endTransparencyLayer();
        }

        for (int i = cached.first; i >= 0 && i <= cached.last; ++i)
            if (! cached.fills[(size_t) i].isEmpty() && ! patternedDimmed (i))
                drawSegment (i, opacityOf (i));
    }

    HoverTarget SingleStackedBarChart::targetAt (juce::Point<float> p, juce::Rectangle<float>) const
    {
        for (int i = 0; i < (int) slices().size(); ++i)
            if (segmentBounds (i).contains (p))
                return { i, -1 };

        return {};
    }

    std::vector<TooltipItem> SingleStackedBarChart::tooltipItems (HoverTarget t) const
    {
        if (t.index < 0 || t.index >= (int) slices().size())
            return {};

        const auto& row = slices()[(size_t) t.index];
        const auto dash = juce::String::charToString (juce::juce_wchar (0x2014));   // SegmentedBar.tsx:206-225
        return { { "Value", row.raw ? formatTooltipValue (row.value) : missingValueLabel(), t.index },
                 { "Percentage", row.raw ? percentageText (t.index) : dash, t.index } };
    }

    std::optional<juce::Point<float>> SingleStackedBarChart::tooltipAnchor (HoverTarget t) const
    {
        const auto box = segmentBounds (t.index);

        if (box.isEmpty())
            return std::nullopt;

        return juce::Point<float> (box.getCentreX(), box.getY());   // SegmentedBar.tsx:35-45: { x: left + width / 2, y: top }
    }
}
