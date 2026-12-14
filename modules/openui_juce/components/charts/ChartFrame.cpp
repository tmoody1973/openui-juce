#include "ChartFrame.h"

#include <algorithm>
#include <cmath>

// Numbers cite the reference (docs/plans/research/m5-reference-behaviour.md): 0.1 chart margins and the empty state, 0.3
// axes and grid, 0.4 the tooltip, 0.5 the legends, 1.1 the x labels. Ours (not the reference's): the series marks, which
// high contrast needs so that nothing is told by colour alone, and the swatch that shows them.
namespace openui::render::charts
{
    namespace
    {
        constexpr float frameMarginTop = 10.0f;      // CHART_MARGIN_TOP
        constexpr float frameLine = 15.0f;           // label extra-small: 12 px at 1.25
        constexpr float frameYTitleBlock = frameLine + 8.0f, frameXTitleBlock = frameLine + 4.0f;
        constexpr float frameLegendGap = 12.0f, frameBesideGap = 20.0f;
        constexpr int frameBesideFrom = 400;         // ChartWithStackedLegend: side by side from this width
        constexpr float frameSwatch = 10.0f, frameMarkedSwatch = 18.0f, frameSwatchText = 6.0f, frameEntryGap = 12.0f;
        constexpr float frameRowItem = 16.0f, frameRowGap = 6.0f;
        constexpr float frameStackedRow = 32.0f;     // StackedLegend row height, padding 4 x 8
        constexpr int frameStackedLimit = 6;         // LEGEND_ITEM_LIMIT
        constexpr float frameTipMin = 128.0f, frameTipMax = 240.0f, frameTipPad = 6.0f, frameTipOffset = 20.0f;
        constexpr float frameTipShift = 8.0f, frameTipRowGap = 4.0f;
        constexpr size_t frameTipCollapseOver = 10, frameTipCollapsedRows = 5;
        constexpr float frameHiddenOpacity = 0.3f;

        juce::Font frameBodyFont()
        {
            return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultSansSerifFontName()).withPointHeight (16.0f));
        }

        float frameTextWidth (const juce::Font& f, const juce::String& s)  { return juce::GlyphArrangement::getStringWidth (f, s); }

        /** A marker as a fillable path: filled shapes, and the cross and plus as two bars. */
        juce::Path frameMarkerPath (theme::MarkerShape shape, juce::Point<float> c, float r)
        {
            juce::Path p;
            const auto bar = std::max (1.0f, r * 0.5f);

            switch (shape)
            {
                case theme::MarkerShape::square:
                    p.addRectangle (c.x - r * 0.85f, c.y - r * 0.85f, r * 1.7f, r * 1.7f);
                    break;
                case theme::MarkerShape::triangle:
                    p.addTriangle (c.x, c.y - r, c.x + r, c.y + r * 0.8f, c.x - r, c.y + r * 0.8f);
                    break;
                case theme::MarkerShape::diamond:
                    p.startNewSubPath (c.x, c.y - r);
                    p.lineTo (c.x + r, c.y);
                    p.lineTo (c.x, c.y + r);
                    p.lineTo (c.x - r, c.y);
                    p.closeSubPath();
                    break;
                case theme::MarkerShape::cross:
                    p.addLineSegment ({ c.x - r, c.y - r, c.x + r, c.y + r }, bar);
                    p.addLineSegment ({ c.x + r, c.y - r, c.x - r, c.y + r }, bar);
                    break;
                case theme::MarkerShape::plus:
                    p.addLineSegment ({ c.x - r, c.y, c.x + r, c.y }, bar);
                    p.addLineSegment ({ c.x, c.y - r, c.x, c.y + r }, bar);
                    break;
                case theme::MarkerShape::circle:
                    p.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
                    break;
            }

            return p;
        }

        /** A path stroked in `dash` (empty: solid). PathStrokeType::createDashedStroke, juce_PathStrokeType.h:145. */
        juce::Path frameStroked (const juce::Path& src, const std::vector<float>& dash, float thickness)
        {
            juce::Path out;

            if (dash.empty())
                juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (out, src);
            else
                juce::PathStrokeType (thickness, juce::PathStrokeType::mitered, juce::PathStrokeType::butt)
                    .createDashedStroke (out, src, dash.data(), (int) dash.size());

            return out;
        }
    }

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
        const auto target = data.empty() ? HoverTarget {} : targetAt (p, plotBounds());

        if (! target.valid())
        {
            clearHover();
            return;
        }

        hover = target;
        hoverPoint = p;
        repaint();
    }

    void ChartFrame::clearHover()
    {
        if (! hover.valid())
            return;

        hover = {};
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

    bool ChartFrame::stackedBeside (int width) const
    {
        return legendStyle == LegendStyle::stacked && width >= frameBesideFrom;
    }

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
            l.legend = { 0.0f, y + frameLegendGap, w, 1.0e6f };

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

        for (const auto& column : data.values)
            for (const auto& v : column)
            {
                const auto n = v.value_or (0.0);   // Number(v) || 0 (utils/yDomain.ts)
                lo = std::min (lo, n);
                hi = std::max (hi, n);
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
            const auto swatch = markIsPlain (i) ? frameSwatch : frameMarkedSwatch;
            const auto itemW = std::min (area.getWidth(), swatch + frameSwatchText + std::ceil (frameTextWidth (font, entries[(size_t) i].name)));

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

    int ChartFrame::getPreferredHeight (int width)
    {
        if (data.empty())
            return chartHeight();

        const auto l = layoutFor (width);
        auto bottom = l.chart.getBottom() + (xTitle.isNotEmpty() ? frameXTitleBlock : 0.0f);

        if (legendStyle != LegendStyle::none && ! legendEntries().empty())
            bottom = std::max (bottom, l.legend.getY() + (float) legendHeightFor (width));

        return (int) std::ceil (bottom);
    }

    //==================================================================================================================
    // Series colours and marks

    namespace
    {
        int framePaletteSlot (int index, int count)
        {
            const auto indices = paletteIndices (std::max (count, 1));
            return index >= 0 && index < (int) indices.size() ? indices[(size_t) index] : ((index % 11) + 11) % 11;
        }
    }

    juce::Colour ChartFrame::seriesColour (int index) const
    {
        return theme::themeOf (*this).chart[(size_t) framePaletteSlot (index, (int) legendEntries().size())];
    }

    const theme::SeriesMark& ChartFrame::seriesMark (int index) const
    {
        return theme::themeOf (*this).seriesMarks[(size_t) framePaletteSlot (index, (int) legendEntries().size())];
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

    void ChartFrame::drawMarker (juce::Graphics& g, juce::Point<float> centre, int series, float radius) const
    {
        const auto& mark = seriesMark (series);
        const auto shape = frameMarkerPath (mark.marker, centre, radius);
        g.setColour (seriesColour (series));
        g.fillPath (shape);

        if (mark.marker != theme::MarkerShape::cross && mark.marker != theme::MarkerShape::plus)
        {
            g.setColour (theme::themeOf (*this).panel);   // the reference's dot ring, $foreground at 1 px
            g.strokePath (shape, juce::PathStrokeType (1.0f));
        }
    }

    void ChartFrame::fillSeries (juce::Graphics& g, const juce::Path& shape, int series) const
    {
        g.setColour (seriesColour (series));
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

    //==================================================================================================================
    // Tooltip

    std::vector<juce::String> ChartFrame::tooltipText() const
    {
        if (! hover.valid())
            return {};

        auto items = tooltipItems (hover);
        std::vector<juce::String> out { tooltipTitle (hover) };
        const auto total = items.size();

        if (total > frameTipCollapseOver)
            items.resize (frameTipCollapsedRows);

        for (const auto& i : items)
            out.push_back (i.name + " " + i.value);

        if (total > frameTipCollapseOver)
            out.push_back ("Click to view all " + juce::String ((int) (total - frameTipCollapsedRows)));

        return out;
    }

    juce::Rectangle<int> ChartFrame::tooltipBounds() const
    {
        if (! hover.valid() || data.empty() || getWidth() <= 0 || getHeight() <= 0)
            return {};

        const auto font = chartLabelFont();
        auto items = tooltipItems (hover);
        const auto total = items.size();
        const bool collapsed = total > frameTipCollapseOver;

        if (collapsed)
            items.resize (frameTipCollapsedRows);

        const bool stacked = items.size() <= 2;
        auto widest = frameTextWidth (font, tooltipTitle (hover));
        float h = frameTipPad * 2.0f + frameLine;

        for (const auto& i : items)
        {
            const auto name = frameTextWidth (font, i.name), value = frameTextWidth (font, i.value);
            widest = std::max (widest, frameSwatch + frameSwatchText + (stacked ? std::max (name, value) : name + frameEntryGap + value));
            h += frameTipRowGap + (stacked ? 2.0f * frameLine : frameLine);
        }

        if (collapsed)
            h += frameTipRowGap + frameLine;

        const auto W = (float) getWidth(), H = (float) getHeight();
        const auto w = std::min (W, juce::jlimit (frameTipMin, frameTipMax, std::ceil (widest) + frameTipPad * 2.0f));
        h = std::min (H, std::ceil (h));

        // placement right-start, offset 20; flip to the left when it does not fit; then shift inside, 8 px clear of the edges
        auto x = std::ceil (hoverPoint.x + frameTipOffset);

        if (x + w > W)
            x = std::floor (hoverPoint.x - frameTipOffset - w);

        x = juce::jlimit (0.0f, W - w, x);
        const auto margin = H - h >= 2.0f * frameTipShift ? frameTipShift : 0.0f;
        const auto y = juce::jlimit (margin, H - h - margin, std::floor (hoverPoint.y));
        return juce::Rectangle<float> (x, y, w, h).toNearestInt();
    }

    void ChartFrame::paintTooltip (juce::Graphics& g)
    {
        const auto box = tooltipBounds().toFloat();

        if (box.isEmpty())
            return;

        const auto& k = theme::themeOf (*this);
        const auto font = chartLabelFont();
        auto items = tooltipItems (hover);
        const auto total = items.size();
        const bool collapsed = total > frameTipCollapseOver;

        if (collapsed)
            items.resize (frameTipCollapsedRows);

        const bool stacked = items.size() <= 2;

        juce::Graphics::ScopedSaveState state (g);
        g.setColour (k.field);
        g.fillRoundedRectangle (box, k.radiusLarge);
        g.setColour (k.border);
        g.drawRoundedRectangle (box.reduced (0.5f), k.radiusLarge, 1.0f);
        g.reduceClipRegion (box.reduced (1.0f).toNearestInt());
        g.setFont (font);

        auto inner = box.reduced (frameTipPad);
        g.setColour (k.ink);
        g.drawText (tooltipTitle (hover), inner.removeFromTop (frameLine), juce::Justification::centredLeft, true);

        for (const auto& i : items)
        {
            inner.removeFromTop (frameTipRowGap);
            auto row = inner.removeFromTop (stacked ? 2.0f * frameLine : frameLine);
            auto swatch = row.removeFromLeft (frameSwatch);
            g.setColour (seriesColour (i.series));
            g.fillRoundedRectangle (juce::Rectangle<float> (frameSwatch, frameSwatch).withCentre ({ swatch.getCentreX(), row.getY() + frameLine / 2.0f }), 2.0f);
            row.removeFromLeft (frameSwatchText);

            if (stacked)
            {
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (i.name, row.removeFromTop (frameLine), juce::Justification::centredLeft, true);
                g.setColour (k.ink);
                g.drawText (i.value, row, juce::Justification::centredLeft, true);
            }
            else
            {
                const auto valueW = std::min (row.getWidth() / 2.0f, std::ceil (frameTextWidth (font, i.value)));
                g.setColour (k.ink);
                g.drawText (i.value, row.removeFromRight (valueW), juce::Justification::centredRight, true);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (i.name, row.withTrimmedRight (frameEntryGap), juce::Justification::centredLeft, true);
            }
        }

        if (collapsed)
        {
            inner.removeFromTop (frameTipRowGap);
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText ("Click to view all " + juce::String ((int) (total - frameTipCollapsedRows)), inner.removeFromTop (frameLine),
                        juce::Justification::centredLeft, true);
        }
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

    void ChartFrame::paintXLabels (juce::Graphics& g, const Layout& l)
    {
        const auto font = chartLabelFont();
        XLabelOptions options;
        options.maxHeight = 0.5 * (l.chart.getHeight() - frameMarginTop);
        const auto plan = planXLabels (data.categories, slotWidth (l.plot), font, options);
        g.setFont (font);
        g.setColour (theme::secondaryInkOf (*this));

        for (int i = 0; i < data.rows(); i += plan.interval)
        {
            const auto cx = categoryCentre (i, l.plot);
            const auto half = (float) plan.labelWidth / 2.0f;
            const auto left = std::max (l.plot.getX(), cx - half), right = std::min (l.plot.getRight(), cx + half);

            if (right <= left)
                continue;

            const auto text = truncateToWidth (data.categories[(size_t) i], right - left, font);
            g.drawText (text, juce::Rectangle<float> (left, l.plot.getBottom() + 4.0f, right - left, frameLine),
                        juce::Justification::centredTop, false);
        }
    }

    void ChartFrame::paintLegend (juce::Graphics& g, const Layout& l)
    {
        if (legendStyle == LegendStyle::none)
            return;

        const auto entries = legendEntries();
        const auto rects = legendRects (l.legend);
        const auto font = chartLabelFont();
        g.setFont (font);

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
                g.setColour (seriesColour (i));
                g.fillRoundedRectangle (juce::Rectangle<float> (frameSwatch, frameSwatch).withCentre ({ row.getX() + frameSwatch / 2.0f, row.getCentreY() }), 2.0f);
                row.removeFromLeft (frameSwatch + 8.0f);
                const auto& e = entries[(size_t) i];
                const auto valueW = std::ceil (frameTextWidth (font, e.value));
                g.setColour (theme::themeOf (*this).ink);
                g.drawText (e.value, row.removeFromRight (valueW), juce::Justification::centredRight, false);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (e.name, row.withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
            }
            else
            {
                const auto swatchW = markIsPlain (i) ? frameSwatch : frameMarkedSwatch;
                paintSwatch (g, r.withWidth (swatchW), i);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (entries[(size_t) i].name, r.withTrimmedLeft (swatchW + frameSwatchText), juce::Justification::centredLeft, true);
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

    //==================================================================================================================
    // Component

    void ChartFrame::mouseMove (const juce::MouseEvent& e)  { hoverAt (e.position); }
    void ChartFrame::mouseExit (const juce::MouseEvent&)    { clearHover(); }
    void ChartFrame::mouseUp (const juce::MouseEvent& e)    { handleClick (e.position); }

    void ChartFrame::lookAndFeelChanged()
    {
        dropThemeCaches();   // the base caches nothing from the theme: colours, marks and fonts are read in paint
        repaint();
    }

    void ChartFrame::parentHierarchyChanged()
    {
        dropThemeCaches();   // a new parent may carry another theme
        repaint();
    }
}
