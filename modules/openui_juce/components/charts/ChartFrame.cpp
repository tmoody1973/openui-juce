#include "ChartFrame.h"
#include "ChartFrameParts.h"

#include <algorithm>
#include <cmath>

// Numbers cite the reference (docs/plans/research/m5-reference-behaviour.md): 0.1 chart margins and the empty state, 0.3
// axes and grid, 0.4 the tooltip, 0.5 the legends, 1.1 the x labels. Ours (not the reference's): the series marks, which
// high contrast needs so that nothing is told by colour alone, and the swatch that shows them.
namespace openui::render::charts
{
    using namespace frameparts;

    ChartFrame::ChartFrame() = default;
    ChartFrame::~ChartFrame() = default;

    //==================================================================================================================
    // State

    template <typename Change>
    void ChartFrame::changing (Change&& change)
    {
        const auto before = getPreferredHeight (getWidth());
        change();

        if (before != getPreferredHeight (getWidth()))
            invalidatePreferredSize();

        repaint();
    }

    void ChartFrame::setData (ChartData d)
    {
        changing ([&]
        {
            data = std::move (d);

            if (hover.index >= data.rows())
                hover = {};

            if (labelHover >= data.rows())
                labelHover = -1;

            const auto entries = legendEntries();
            const bool anyShown = std::any_of (entries.begin(), entries.end(), [&] (const LegendEntry& e) { return hidden.count (e.name) == 0; });

            if (! anyShown)
                hidden.clear();   // never every series hidden: the last shown one stays
        });
    }

    bool ChartFrame::isHidden (int entry) const
    {
        const auto entries = legendEntries();
        return entry >= 0 && entry < (int) entries.size() && hidden.count (entries[(size_t) entry].name) > 0;
    }

    bool ChartFrame::toggleSeries (int entry)
    {
        const auto entries = legendEntries();

        if (entry < 0 || entry >= (int) entries.size())
            return false;

        const auto& name = entries[(size_t) entry].name;

        if (hidden.count (name) == 0)
        {
            const auto shown = std::count_if (entries.begin(), entries.end(), [&] (const LegendEntry& e) { return hidden.count (e.name) == 0; });

            if (shown <= 1)
                return false;   // useSeriesVisibility.ts:17-18
        }

        changing ([&] { if (hidden.erase (name) == 0) hidden.insert (name); });
        return true;
    }

    void ChartFrame::hoverAt (juce::Point<float> p)
    {
        const auto labels = xLabelsFor (layoutFor (getWidth()));
        const auto cut = std::find_if (labels.begin(), labels.end(), [&] (const XLabel& x) { return x.drawn != x.full && x.box.contains (p); });

        if (cut != labels.end())
        {
            hover = {};
            labelHover = cut->index;
            hoverPoint = p;
            repaint();
            return;
        }

        const auto target = data.empty() ? HoverTarget {} : targetAt (p, plotBounds());

        if (! target.valid())
        {
            clearHover();
            return;
        }

        hover = target;
        labelHover = -1;
        hoverPoint = p;
        repaint();
    }

    void ChartFrame::clearHover()
    {
        if (! hover.valid() && labelHover < 0)
            return;

        hover = {};
        labelHover = -1;
        repaint();
    }

    void ChartFrame::handleClick (juce::Point<float> p)
    {
        if (showMoreBounds().toFloat().contains (p))
        {
            changing ([this] { stackedExpanded = ! stackedExpanded; });
            return;
        }

        const auto count = (int) legendEntries().size();

        for (int i = 0; i < count; ++i)
            if (legendEntryBounds (i).toFloat().contains (p))
            {
                if (legendToggles)
                    toggleSeries (i);

                return;
            }
    }

    void ChartFrame::applyCartesianProps (const ComponentProps& p, const RenderContext& ctx)
    {
        const auto& props = p.props;
        const auto height = toChartNumber (props["height"]);

        changing ([&]
        {
            xTitle = props["xLabel"].isString() ? props["xLabel"].toString() : juce::String();
            yTitle = props["yLabel"].isString() ? props["yLabel"].toString() : juce::String();
            requestedHeight = height && *height >= 1.0 ? std::optional<int> ((int) *height) : std::nullopt;
            cardSlot = ctx.cardSlot;
        });

        setData (buildChartData (props["labels"], props["series"]));
    }

    void ChartFrame::setAxisTitles (const juce::String& x, const juce::String& y)  { changing ([&] { xTitle = x; yTitle = y; }); }
    void ChartFrame::setRequestedHeight (std::optional<int> h)                     { changing ([&] { requestedHeight = h; }); }
    void ChartFrame::setCardSlot (CardSlot slot)                                    { changing ([&] { cardSlot = slot; }); }

    int ChartFrame::chartHeight() const
    {
        if (compactInCompositeBody && cardSlot == CardSlot::compositeBody)
            return compositeBodyHeight;   // the slot's injected size wins over the chart's own (m5-rulings.md Ruling 10)

        return requestedHeight.value_or (defaultHeight);
    }

    //==================================================================================================================
    // Layout

    ChartFrame::Layout ChartFrame::layoutFor (int width) const
    {
        Layout l;
        const auto w = (float) width;
        float y = yTitle.isNotEmpty() && ! data.empty() ? frameYTitleBlock : 0.0f;
        const auto chartW = stackedBeside (width) ? std::max (0.0f, (w - frameBesideGap) / 2.0f) : w;
        l.chart = { 0.0f, y, chartW, (float) chartHeight() };
        y = l.chart.getBottom() + (xTitle.isNotEmpty() && ! data.empty() ? frameXTitleBlock : 0.0f);

        if (stackedBeside (width))
            l.legend = { chartW + frameBesideGap, l.chart.getY(), w - chartW - frameBesideGap, 1.0e6f };
        else if (legendStyle != LegendStyle::none)
            l.legend = { 0.0f, y + frameLegendGap + (legendSeparator ? frameSeparatorHeight + frameLegendGap : 0.0f), w, 1.0e6f };

        if (! cartesian || data.empty())
        {
            l.plot = l.chart.withTrimmedTop (frameMarginTop);
            return l;
        }

        const auto font = chartLabelFont();
        const auto [lo, hi] = valueExtent();
        const auto domain = LinearScale { { lo, hi }, { 0.0, 1.0 } }.nice();
        std::vector<juce::String> labels;

        if (data.seriesCount() > 0)   // useYAxisWidth.ts: the default width until there is something to measure
            for (auto t : domain.ticks())
                labels.push_back (formatTick (t));

        l.yAxisWidth = (float) yAxisWidth (labels, font);
        const auto plotW = std::max (1.0f, chartW - l.yAxisWidth);
        const auto drawable = l.chart.getHeight() - frameMarginTop;
        XLabelOptions options;
        options.maxHeight = 0.5 * drawable;   // MAX_X_AXIS_HEIGHT_SHARE
        const auto band = (float) planXLabels (data.categories, plotW / (float) data.rows(), font, options).height;
        l.plot = { l.chart.getX() + l.yAxisWidth, l.chart.getY() + frameMarginTop, plotW, std::max (1.0f, drawable - band) };
        l.scale = { domain.domain, { l.plot.getBottom(), l.plot.getY() } };
        l.ticks = l.scale.ticks (tickCountFor (l.plot.getHeight()));
        return l;
    }

    juce::Rectangle<float> ChartFrame::plotBounds() const  { return layoutFor (getWidth()).plot; }

    std::vector<double> ChartFrame::yTicks() const  { return layoutFor (getWidth()).ticks; }

    LinearScale ChartFrame::yScale (juce::Rectangle<float> plot) const
    {
        const auto [lo, hi] = valueExtent();
        return { LinearScale { { lo, hi }, { 0.0, 1.0 } }.nice().domain, { plot.getBottom(), plot.getY() } };
    }

    float ChartFrame::slotWidth (juce::Rectangle<float> plot) const
    {
        return plot.getWidth() / (float) std::max (1, data.rows());
    }

    float ChartFrame::categoryCentre (int index, juce::Rectangle<float> plot) const
    {
        return plot.getX() + ((float) index + 0.5f) * slotWidth (plot);
    }

    std::pair<double, double> ChartFrame::valueExtent() const
    {
        double lo = includeZero ? 0.0 : HUGE_VAL, hi = includeZero ? 0.0 : -HUGE_VAL;

        // useChartData.ts:30-33 filters hidden series out of `dataKeys`, which is all the y scale is built from (R-C13)
        for (size_t s = 0; s < data.values.size(); ++s)
        {
            if (isHidden ((int) s))
                continue;

            for (const auto& v : data.values[s])
            {
                const auto n = v.value_or (0.0);   // Number(v) || 0 (utils/yDomain.ts)
                lo = std::min (lo, n);
                hi = std::max (hi, n);
            }
        }

        return lo <= hi ? std::pair { lo, hi } : std::pair { 0.0, 0.0 };
    }

    std::vector<LegendEntry> ChartFrame::legendEntries() const
    {
        std::vector<LegendEntry> out;

        for (const auto& name : data.series)
            out.push_back ({ name, {} });

        return out;
    }

    juce::String ChartFrame::tooltipTitle (HoverTarget t) const
    {
        return t.index >= 0 && t.index < data.rows() ? data.categories[(size_t) t.index] : juce::String();
    }

    int ChartFrame::getPreferredHeight (int width)
    {
        lastAskedWidth = width;

        if (data.empty())
            return lastPreferredHeight = chartHeight();

        const auto l = layoutFor (width);
        auto bottom = l.chart.getBottom() + (xTitle.isNotEmpty() ? frameXTitleBlock : 0.0f);

        if (legendStyle != LegendStyle::none && ! legendEntries().empty())
            bottom = std::max (bottom, l.legend.getY() + (float) legendHeightFor (width));

        return lastPreferredHeight = (int) std::ceil (bottom);
    }

    //==================================================================================================================
    // Series colours and marks

    int ChartFrame::paletteSlot (int index) const
    {
        return paletteInOrder ? ((index % 11) + 11) % 11 : framePaletteSlot (index, (int) legendEntries().size());
    }

    juce::Colour ChartFrame::seriesColour (int index) const
    {
        return theme::themeOf (*this).chart[(size_t) paletteSlot (index)];
    }

    const theme::SeriesMark& ChartFrame::seriesMark (int index) const
    {
        return theme::themeOf (*this).seriesMarks[(size_t) paletteSlot (index)];
    }

    bool ChartFrame::markIsPlain (int index) const
    {
        const auto& m = seriesMark (index);
        return m.dash.empty() && m.marker == theme::MarkerShape::circle;
    }

    void ChartFrame::strokeSeries (juce::Graphics& g, const juce::Path& path, int series, float thickness) const
    {
        g.setColour (seriesColour (series));
        g.fillPath (frameStroked (path, seriesMark (series).dash, thickness));
    }

    void ChartFrame::drawMarker (juce::Graphics& g, juce::Point<float> centre, int series, float radius, float ringWidth, float alpha) const
    {
        const auto& mark = seriesMark (series);
        const auto shape = frameMarkerPath (mark.marker, centre, radius);
        g.setColour (seriesColour (series).withMultipliedAlpha (alpha));   // fill-opacity
        g.fillPath (shape);

        if (mark.marker != theme::MarkerShape::cross && mark.marker != theme::MarkerShape::plus)
        {
            g.setColour (theme::themeOf (*this).panel.withMultipliedAlpha (alpha));   // the reference's dot ring, $foreground at 1 px; stroke-opacity
            g.strokePath (shape, juce::PathStrokeType (ringWidth));
        }
    }

    void ChartFrame::fillSeries (juce::Graphics& g, const juce::Path& shape, int series, float brightness) const
    {
        g.setColour (brightness == 1.0f ? seriesColour (series) : frameBrightened (seriesColour (series), brightness));   // 1: the exact palette colour, no HSB round trip
        g.fillPath (shape);

        if (markIsPlain (series))
            return;

        // The pattern: the series' marker tiled across the shape, and its dash around the edge, in the panel colour.
        const auto& mark = seriesMark (series);
        const auto box = shape.getBounds();
        juce::Path tiles;
        constexpr float step = 8.0f, r = 2.0f;

        for (float y = box.getY() + step / 2.0f; y < box.getBottom(); y += step)
            for (float x = box.getX() + step / 2.0f; x < box.getRight(); x += step)
                tiles.addPath (frameMarkerPath (mark.marker, { x, y }, r));

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        g.setColour (theme::themeOf (*this).panel);
        g.fillPath (tiles);

        if (! mark.dash.empty())
            g.fillPath (frameStroked (shape, mark.dash, 1.5f));
    }

    //==================================================================================================================
    // Painting

    void ChartFrame::paint (juce::Graphics& g)
    {
        if (data.empty())
        {
            paintEmpty (g);
            return;
        }

        const auto l = layoutFor (getWidth());

        if (cartesian)
            paintAxes (g, l);

        paintPlot (g, l.plot);

        if (cartesian)
            paintXLabels (g, l);

        paintLegend (g, l);
        paintTooltip (g);
    }

    void ChartFrame::paintEmpty (juce::Graphics& g)
    {
        g.setColour (theme::secondaryInkOf (*this));   // chartBase.scss:95-105
        g.setFont (frameBodyFont());
        g.drawText ("No data available", getLocalBounds().withHeight (chartHeight()).toFloat(), juce::Justification::centred, true);
    }

    void ChartFrame::paintAxes (juce::Graphics& g, const Layout& l)
    {
        const auto& k = theme::themeOf (*this);
        const auto font = chartLabelFont();
        const bool spansNegative = l.scale.domain[0] < 0.0;
        const float dash[] { 3.0f, 3.0f };
        g.setFont (font);

        for (auto t : l.ticks)
        {
            const auto y = std::round ((float) l.scale (t)) + 0.5f;
            juce::Path line;
            line.startNewSubPath (l.plot.getX(), y);
            line.lineTo (l.plot.getRight(), y);
            g.setColour (k.border);

            if (spansNegative && std::fpclassify (t) == FP_ZERO)
                g.strokePath (line, juce::PathStrokeType (1.0f));   // the zero line, solid only when the domain spans negatives
            else
            {
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dash, 2);
                g.fillPath (dashed);
            }

            g.setColour (theme::secondaryInkOf (*this));
            g.drawText (formatTick (t), juce::Rectangle<float> (l.chart.getX(), y - frameLine / 2.0f, l.yAxisWidth - 8.0f, frameLine),
                        juce::Justification::centredRight, false);
        }

        if (yTitle.isNotEmpty())
            g.drawText (yTitle, juce::Rectangle<float> (0.0f, 0.0f, l.chart.getWidth(), frameLine), juce::Justification::centredLeft, true);

        if (xTitle.isNotEmpty())
            g.drawText (xTitle, juce::Rectangle<float> (l.plot.getX(), l.chart.getBottom() + 4.0f, l.plot.getWidth(), frameLine),
                        juce::Justification::centred, true);
    }

    std::vector<ChartFrame::XLabel> ChartFrame::xLabelsFor (const Layout& l) const
    {
        std::vector<XLabel> out;

        if (! cartesian || data.empty())
            return out;

        const auto font = chartLabelFont();
        XLabelOptions options;
        options.maxHeight = 0.5 * (l.chart.getHeight() - frameMarginTop);
        const auto plan = planXLabels (data.categories, slotWidth (l.plot), font, options);

        for (int i = 0; i < data.rows(); i += plan.interval)
        {
            const auto cx = categoryCentre (i, l.plot);
            const auto half = (float) plan.labelWidth / 2.0f;
            const auto left = std::max (l.plot.getX(), cx - half), right = std::min (l.plot.getRight(), cx + half);

            if (right <= left)
                continue;

            const auto& full = data.categories[(size_t) i];
            const auto drawn = truncateToWidth (full, right - left, font);
            const auto textHalf = frameTextWidth (font, drawn) / 2.0f;
            // CondensedXAxis.tsx:96-113: the text stays on the category centre, pushed only as far as keeps it in its box;
            // the hover box is the whole clamped label box, the axis band's height
            const auto x = std::min (std::max (cx, left + textHalf), right - textHalf);
            out.push_back ({ i, full, drawn, { left, l.plot.getBottom(), right - left, (float) plan.height }, x });
        }

        return out;
    }

    std::optional<ChartFrame::XLabel> ChartFrame::cutLabelHovered() const
    {
        if (labelHover < 0)
            return std::nullopt;

        for (auto& label : xLabelsFor (layoutFor (getWidth())))
            if (label.index == labelHover && label.drawn != label.full)
                return label;

        return std::nullopt;
    }

    void ChartFrame::paintXLabels (juce::Graphics& g, const Layout& l)
    {
        const auto font = chartLabelFont();
        g.setFont (font);
        g.setColour (theme::secondaryInkOf (*this));

        for (const auto& label : xLabelsFor (l))
        {
            const auto w = std::ceil (frameTextWidth (font, label.drawn)) + 2.0f;
            g.drawText (label.drawn, juce::Rectangle<float> (label.x - w / 2.0f, l.plot.getBottom() + 4.0f, w, frameLine),
                        juce::Justification::centredTop, false);
        }
    }

    //==================================================================================================================
    // Component

    void ChartFrame::mouseMove (const juce::MouseEvent& e)  { hoverAt (e.position); }
    void ChartFrame::mouseExit (const juce::MouseEvent&)    { clearHover(); }
    void ChartFrame::mouseUp (const juce::MouseEvent& e)    { handleClick (e.position); }

    void ChartFrame::lookAndFeelChanged()
    {
        dropThemeCaches();   // the base caches nothing from the theme: colours, marks and fonts are read in paint

        // High contrast widens the row legend's swatches, which can wrap the legend: tell the parent so it lays out again.
        // Ask at the width the component has now (the parent may have probed at another one), else at the last probe.
        const auto before = lastPreferredHeight;
        const auto askAt = getWidth() > 0 ? getWidth() : lastAskedWidth;

        if (askAt >= 0 && getPreferredHeight (askAt) != before)
            invalidatePreferredSize();

        repaint();
    }

    void ChartFrame::parentHierarchyChanged()
    {
        dropThemeCaches();   // a new parent may carry another theme
        repaint();
    }
}
