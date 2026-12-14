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
        const auto total = visibleTotal();
        float x = track.getX();

        for (int i = 0; i < (int) slices().size(); ++i)
        {
            const auto& row = slices()[(size_t) i];

            if (! row.raw)   // a missing segment is not rendered (SegmentedBar.tsx:183)
            {
                if (i == entry)
                    return {};

                continue;
            }

            const auto share = total > 0.0 ? (float) (std::max (0.0, row.value) / total) : 0.0f;   // segmentedBarGeometry.ts:25-28
            const auto width = std::max (minSegmentWidth, share * track.getWidth());

            if (i == entry)
                return { x, track.getY(), width, track.getHeight() };

            x += width;
        }

        return {};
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
        const auto track = trackBounds();
        juce::Path shape;
        shape.addRoundedRectangle (track, k.radiusSmall);
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        g.setColour (k.hairline);
        g.fillPath (shape);

        for (int i = 0; i < (int) slices().size(); ++i)
        {
            const auto box = segmentBounds (i);

            if (box.isEmpty())
                continue;

            const auto opacity = opacityOf (i);

            if (opacity < 1.0f)
                g.beginTransparencyLayer (opacity);

            juce::Path segment;
            segment.addRectangle (box);
            fillSeries (g, segment, i);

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
}
