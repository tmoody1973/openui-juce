#include "ChartFrame.h"
#include "ChartFrameParts.h"

// ChartFrame's legends (research 0.5): the row legend (DefaultLegend) and the stacked legend (StackedLegend), and the
// swatch both draw.
namespace openui::render::charts
{
    using namespace frameparts;

    bool ChartFrame::stackedBeside (int width) const
    {
        return legendStyle == LegendStyle::stacked && width >= frameBesideFrom;
    }

    int ChartFrame::visibleStackedRows (int n) const
    {
        return n > frameStackedLimit && ! stackedExpanded ? frameStackedLimit : n;
    }

    std::vector<juce::Rectangle<int>> ChartFrame::legendRects (juce::Rectangle<float> area, const std::vector<LegendEntry>& entries) const
    {
        std::vector<juce::Rectangle<int>> out;

        if (legendStyle == LegendStyle::stacked)
        {
            const auto shown = visibleStackedRows ((int) entries.size());

            for (int i = 0; i < (int) entries.size(); ++i)
                out.push_back (i < shown ? juce::Rectangle<float> (area.getX(), area.getY() + (float) i * frameStackedRow,
                                                                                    area.getWidth(), frameStackedRow).toNearestInt()
                                                        : juce::Rectangle<int>());
            return out;
        }

        const auto font = chartLabelFont();
        float x = area.getX(), y = area.getY();

        for (int i = 0; i < (int) entries.size(); ++i)
        {
            const auto swatch = frameSwatchWidth (markIsPlain (i));
            const auto itemW = std::min (area.getWidth(), swatch + frameSwatchText + std::ceil (frameTextWidth (font, frameRowText (entries[(size_t) i]))));

            if (x > area.getX() && x + itemW > area.getRight())
            {
                x = area.getX();
                y += frameRowItem + frameRowGap;
            }

            out.push_back (juce::Rectangle<float> (x, y, itemW, frameRowItem).toNearestInt());
            x += itemW + frameEntryGap;
        }

        return out;
    }

    int ChartFrame::legendHeightFor (int width) const
    {
        const auto& l = layoutFor (width);
        const auto entries = legendEntries();
        float bottom = l.legend.getY();

        for (const auto& r : legendRects (l.legend, entries))
            bottom = std::max (bottom, (float) r.getBottom());

        if (legendStyle == LegendStyle::stacked && (int) entries.size() > frameStackedLimit)
            bottom += frameStackedRow;   // the Show more / Show less row

        return (int) std::ceil (bottom - l.legend.getY());
    }

    juce::Rectangle<int> ChartFrame::legendEntryBounds (int entry) const
    {
        if (legendStyle == LegendStyle::none || data.empty())
            return {};

        const auto rects = legendRects (layoutFor (getWidth()).legend, legendEntries());
        return entry >= 0 && entry < (int) rects.size() ? rects[(size_t) entry] : juce::Rectangle<int>();
    }

    juce::Rectangle<int> ChartFrame::showMoreBounds() const
    {
        if (legendStyle != LegendStyle::stacked || data.empty() || legendCount() <= frameStackedLimit)
            return {};

        const auto legend = layoutFor (getWidth()).legend;
        return juce::Rectangle<float> (legend.getX(), legend.getY() + (float) visibleStackedRows (legendCount()) * frameStackedRow,
                                       legend.getWidth(), frameStackedRow).toNearestInt();
    }

    void ChartFrame::paintSwatch (juce::Graphics& g, juce::Rectangle<float> area, int series, float alpha) const
    {
        const auto c = area.getCentre();

        if (markIsPlain (series))
        {
            g.setColour (seriesColour (series).withMultipliedAlpha (alpha));   // DefaultLegend: 10 x 10, radius 2
            g.fillRoundedRectangle (juce::Rectangle<float> (frameSwatch, frameSwatch).withCentre (c), theme::themeOf (*this).radiusSmall);
            return;
        }

        juce::Path line;
        line.startNewSubPath (area.getX(), c.y);
        line.lineTo (area.getX() + frameMarkedSwatch, c.y);

        strokeSeries (g, line, series, 2.0f, alpha);
        drawMarker (g, { area.getX() + frameMarkedSwatch / 2.0f, c.y }, series, 3.5f, 1.0f, alpha);
    }

    void ChartFrame::paintLegend (juce::Graphics& g, const Layout& l)
    {
        if (legendStyle == LegendStyle::none)
            return;

        const auto entries = legendEntries();
        const auto rects = legendRects (l.legend, entries);
        const auto font = chartLabelFont();
        const auto& k = theme::themeOf (*this);
        g.setFont (font);

        if (legendSeparator && ! entries.empty())
        {
            g.setColour (k.hairline);   // --openui-border-default: the faint rule token
            g.fillRect (0.0f, l.legend.getY() - frameLegendGap - frameSeparatorHeight, l.legend.getWidth(), frameSeparatorHeight);
        }

        // A faded marked swatch (high contrast only) is the marker drawn over its own line: both at alpha keep alpha squared of the
        // marker's contrast. All of them share one layer, opened after the loop, so the cost is one image per paint however many
        // entries are hidden (N-1, B-1).
        std::vector<std::pair<int, juce::Rectangle<float>>> fadedMarked;
        const auto paintLegendSwatch = [&] (juce::Rectangle<float> area, int series, float alpha)
        {
            if (alpha < 1.0f && ! markIsPlain (series))
                fadedMarked.emplace_back (series, area);
            else
                paintSwatch (g, area, series, alpha);
        };

        for (int i = 0; i < (int) rects.size(); ++i)
        {
            const auto r = rects[(size_t) i].toFloat();

            if (r.isEmpty())
                continue;

            // a hidden entry is faded through the alpha of its swatch and text: its pieces do not overlap, so no layer is needed
            const auto alpha = isHidden (i) ? frameHiddenOpacity : 1.0f;
            const auto plain = markIsPlain (i);
            const auto swatchW = frameSwatchWidth (plain);

            if (legendStyle == LegendStyle::stacked)
            {
                auto row = r.reduced (8.0f, 4.0f);
                paintLegendSwatch (row.withWidth (swatchW), i, alpha);   // the series mark in high contrast, as the row legend
                row.removeFromLeft (swatchW + 8.0f);
                const auto& e = entries[(size_t) i];
                const auto valueW = std::ceil (frameTextWidth (font, e.value));
                g.setColour (k.ink.withMultipliedAlpha (alpha));
                g.drawText (e.value, row.removeFromRight (valueW), juce::Justification::centredRight, false);
                g.setColour (theme::secondaryInkOf (*this).withMultipliedAlpha (alpha));
                g.drawText (e.name, row.withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
            }
            else
            {
                paintLegendSwatch (r.withWidth (swatchW), i, alpha);
                g.setColour (theme::secondaryInkOf (*this).withMultipliedAlpha (alpha));
                g.drawText (frameRowText (entries[(size_t) i]), r.withTrimmedLeft (swatchW + frameSwatchText), juce::Justification::centredLeft, true);
            }
        }

        if (! fadedMarked.empty())
        {
            juce::Rectangle<float> box;

            for (const auto& f : fadedMarked)
                box = box.isEmpty() ? f.second : box.getUnion (f.second);

            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (box.expanded (frameMarkedSwatch).toNearestIntEdges());   // the layer's image is the swatches' box, not the chart
            g.beginTransparencyLayer (frameHiddenOpacity);

            for (const auto& f : fadedMarked)
                paintSwatch (g, f.second, f.first, 1.0f);

            g.endTransparencyLayer();
        }

        if (const auto more = showMoreBounds().toFloat(); ! more.isEmpty())
        {
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText (stackedExpanded ? "Show less" : "Show more", more.reduced (8.0f, 4.0f), juce::Justification::centredLeft, false);
        }
    }
}
