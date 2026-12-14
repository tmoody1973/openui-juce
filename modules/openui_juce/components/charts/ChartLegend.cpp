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

    int ChartFrame::visibleStackedRows() const
    {
        const auto n = (int) legendEntries().size();
        return n > frameStackedLimit && ! stackedExpanded ? frameStackedLimit : n;
    }

    std::vector<juce::Rectangle<int>> ChartFrame::legendRects (juce::Rectangle<float> area) const
    {
        std::vector<juce::Rectangle<int>> out;
        const auto entries = legendEntries();

        if (legendStyle == LegendStyle::stacked)
        {
            for (int i = 0; i < (int) entries.size(); ++i)
                out.push_back (i < visibleStackedRows() ? juce::Rectangle<float> (area.getX(), area.getY() + (float) i * frameStackedRow,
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
        const auto l = layoutFor (width);
        float bottom = l.legend.getY();

        for (const auto& r : legendRects (l.legend))
            bottom = std::max (bottom, (float) r.getBottom());

        if (legendStyle == LegendStyle::stacked && (int) legendEntries().size() > frameStackedLimit)
            bottom += frameStackedRow;   // the Show more / Show less row

        return (int) std::ceil (bottom - l.legend.getY());
    }

    juce::Rectangle<int> ChartFrame::legendEntryBounds (int entry) const
    {
        if (legendStyle == LegendStyle::none || data.empty())
            return {};

        const auto rects = legendRects (layoutFor (getWidth()).legend);
        return entry >= 0 && entry < (int) rects.size() ? rects[(size_t) entry] : juce::Rectangle<int>();
    }

    juce::Rectangle<int> ChartFrame::showMoreBounds() const
    {
        if (legendStyle != LegendStyle::stacked || data.empty() || (int) legendEntries().size() <= frameStackedLimit)
            return {};

        const auto legend = layoutFor (getWidth()).legend;
        return juce::Rectangle<float> (legend.getX(), legend.getY() + (float) visibleStackedRows() * frameStackedRow,
                                       legend.getWidth(), frameStackedRow).toNearestInt();
    }

    void ChartFrame::paintSwatch (juce::Graphics& g, juce::Rectangle<float> area, int series) const
    {
        const auto c = area.getCentre();

        if (markIsPlain (series))
        {
            g.setColour (seriesColour (series));   // DefaultLegend: 10 x 10, radius 2
            g.fillRoundedRectangle (juce::Rectangle<float> (frameSwatch, frameSwatch).withCentre (c), 2.0f);
            return;
        }

        juce::Path line;
        line.startNewSubPath (area.getX(), c.y);
        line.lineTo (area.getX() + frameMarkedSwatch, c.y);
        strokeSeries (g, line, series, 2.0f);
        drawMarker (g, { area.getX() + frameMarkedSwatch / 2.0f, c.y }, series, 3.5f);
    }

    void ChartFrame::paintLegend (juce::Graphics& g, const Layout& l)
    {
        if (legendStyle == LegendStyle::none)
            return;

        const auto entries = legendEntries();
        const auto rects = legendRects (l.legend);
        const auto font = chartLabelFont();
        g.setFont (font);

        if (legendSeparator && ! entries.empty())
        {
            g.setColour (theme::themeOf (*this).hairline);   // --openui-border-default: the faint rule token
            g.fillRect (0.0f, l.legend.getY() - frameLegendGap - frameSeparatorHeight, l.legend.getWidth(), frameSeparatorHeight);
        }

        for (int i = 0; i < (int) rects.size(); ++i)
        {
            const auto r = rects[(size_t) i].toFloat();

            if (r.isEmpty())
                continue;

            const bool faded = isHidden (i);

            if (faded)
                g.beginTransparencyLayer (frameHiddenOpacity);

            if (legendStyle == LegendStyle::stacked)
            {
                auto row = r.reduced (8.0f, 4.0f);
                const auto swatchW = frameSwatchWidth (markIsPlain (i));
                paintSwatch (g, row.withWidth (swatchW), i);   // the series mark in high contrast, as the row legend
                row.removeFromLeft (swatchW + 8.0f);
                const auto& e = entries[(size_t) i];
                const auto valueW = std::ceil (frameTextWidth (font, e.value));
                g.setColour (theme::themeOf (*this).ink);
                g.drawText (e.value, row.removeFromRight (valueW), juce::Justification::centredRight, false);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (e.name, row.withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
            }
            else
            {
                const auto swatchW = frameSwatchWidth (markIsPlain (i));
                paintSwatch (g, r.withWidth (swatchW), i);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (frameRowText (entries[(size_t) i]), r.withTrimmedLeft (swatchW + frameSwatchText), juce::Justification::centredLeft, true);
            }

            if (faded)
                g.endTransparencyLayer();
        }

        if (const auto more = showMoreBounds().toFloat(); ! more.isEmpty())
        {
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText (stackedExpanded ? "Show less" : "Show more", more.reduced (8.0f, 4.0f), juce::Justification::centredLeft, false);
        }
    }
}
