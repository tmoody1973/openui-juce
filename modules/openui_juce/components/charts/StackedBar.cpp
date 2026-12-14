#include "RoundCharts.h"
#include "ChartFrameParts.h"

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
        const auto total = visibleTotal();

        if (layout.valid && juce::exactlyEqual (layout.width, track.getWidth()) && juce::exactlyEqual (layout.total, total) && layout.boxes.size() == slices().size())
            return layout;

        ++layoutCount;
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

        layout.valid = true;
        layout.width = track.getWidth();
        layout.total = total;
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
        layout.valid = false;   // nothing in the layout reads the theme today, but a cache that outlives a theme change is the next bug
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
        juce::Path shape;
        shape.addRoundedRectangle (trackBounds(), k.radiusMedium);   // radius-s, R-C25
        g.setColour (k.ground);                                      // --openui-background, R-C25
        g.fillPath (shape);

        juce::Graphics::ScopedSaveState clipped (g);
        g.reduceClipRegion (shape);   // .openui-segmented-bar { overflow: hidden }

        int first = -1, last = -1;

        for (int i = 0; i < (int) slices().size(); ++i)
            if (! segmentBounds (i).isEmpty())
            {
                first = first < 0 ? i : first;
                last = i;
            }

        for (int i = first; i >= 0 && i <= last; ++i)
        {
            const auto box = segmentBounds (i);

            if (box.isEmpty())
                continue;

            const auto opacity = opacityOf (i);

            if (opacity < 1.0f)
                g.beginTransparencyLayer (opacity);

            // radius-xs on the outer corners of the first and last segment only (:first-child, :last-child)
            juce::Path segment;
            segment.addRoundedRectangle (box.getX(), box.getY(), box.getWidth(), box.getHeight(), k.radiusSmall, k.radiusSmall,
                                         i == first, i == last, i == first, i == last);
            fillSeries (g, segment, i);

            {
                juce::Graphics::ScopedSaveState state (g);   // the segment is overflow: hidden
                g.reduceClipRegion (segment);
                const auto dark = k.ink.getBrightness() > k.panel.getBrightness();
                g.setColour (k.link.withAlpha (dark ? lineAlphaDark : lineAlphaLight));   // --openui-border-accent-emphasis, R-C25
                g.fillRect (segmentLineBounds (i));
            }

            if (opacity < 1.0f)
                g.endTransparencyLayer();
        }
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
