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

    juce::Rectangle<float> SingleStackedBarChart::segmentBounds (int entry) const
    {
        const auto track = trackBounds();
        int rendered = 0;

        for (const auto& row : slices())   // a segment with no data is not rendered (SegmentedBar.tsx:183), so it has no gap either
            rendered += row.raw ? 1 : 0;

        // a flex row whose children total 100% of the content box shrinks each in proportion to its basis, so each segment
        // is its share of what the padding and the gaps leave (segmentedBar.css:1)
        const auto room = std::max (0.0f, track.getWidth() - 2.0f * padding - (float) std::max (0, rendered - 1) * gap);
        const auto total = visibleTotal();
        float x = track.getX() + padding;

        for (int i = 0; i < (int) slices().size(); ++i)
        {
            const auto& row = slices()[(size_t) i];

            if (! row.raw)
            {
                if (i == entry)
                    return {};

                continue;
            }

            const auto share = total > 0.0 ? (float) (std::max (0.0, row.value) / total) : 0.0f;   // segmentedBarGeometry.ts:25-28
            const auto width = std::max (minSegmentWidth, share * room);

            if (i == entry)
                return { x, track.getY() + padding, width, track.getHeight() - 2.0f * padding };

            x += width + gap;
        }

        return {};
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
                g.setColour (k.panel);                       // --openui-border-accent-emphasis, R-C25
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
