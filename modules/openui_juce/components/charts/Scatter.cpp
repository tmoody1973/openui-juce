#include "Scatter.h"
#include "ChartFrameParts.h"

#include <algorithm>
#include <cmath>
#include <limits>

// ScatterChart, ScatterSeries and Point (task 1.6, MOO-949). Every number cites the reference source (@openuidev/react-ui
// src/components/Charts/ScatterChart and hooks/cartesian/useScatterChartOrchestrator.ts, d3-scale 4); R-C26 onwards in
// docs/plans/m5-rulings-charts.md records where the source and the research notes disagree.
namespace openui::render::charts
{
    namespace
    {
        using namespace frameparts;

        /** ScatterSeries and Point: data only, as Series and Slice are. They draw nothing; the chart reads the datasets from its own
            `datasets` prop and hides the ScatterSeries parts it mounts. */
        class ScatterDataPart final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };

        bool scIsPart (const juce::var& v, const char* type)
        {
            const auto* c = lang::asComponent (v);
            return c != nullptr && c->type == type;
        }

        /** scatterChartUtils.ts toPlottableScatterData and ScatterChart.ts: a point is kept when x and y both coerce to a number. */
        std::vector<ScatterChart::Dataset> scReadDatasets (const juce::var& datasets)
        {
            std::vector<ScatterChart::Dataset> out;

            for (const auto& item : asArray (datasets))
            {
                if (! scIsPart (item, "ScatterSeries"))
                    continue;   // the validator takes any component in a component slot (spec 8.4); a wrong one draws nothing

                ScatterChart::Dataset set;
                set.name = item["name"].isString() ? item["name"].toString() : juce::String();   // name ?? ""
                int written = 0;

                for (const auto& pt : asArray (item["points"]))
                {
                    const auto index = written++;

                    if (! scIsPart (pt, "Point"))
                        continue;

                    const auto x = toChartNumber (pt["x"]), y = toChartNumber (pt["y"]);

                    if (x && y)
                        set.points.push_back ({ *x, *y, index });
                }

                out.push_back (std::move (set));
            }

            return out;
        }

        juce::String scLabel (const std::optional<juce::String>& label, const char* fallback)
        {
            return label ? *label : juce::String (fallback);   // xAxisLabel ?? "X"
        }
    }

    //==================================================================================================================
    ScatterChart::ScatterChart()
    {
        legendStyle = LegendStyle::row;
        cartesian = false;      // the numeric axes are painted here, not by the base
        includeZero = false;    // the domain is the data's own (useScatterChartOrchestrator.ts:111-132)
    }

    void ScatterChart::update (const ComponentProps& p, const RenderContext& ctx)
    {
        const auto hoveredBefore = hoverTarget().valid() ? pointOf (hoverTarget()) : std::make_pair (-1, -1);   // (dataset, point), not the flat index
        sets = scReadDatasets (p.props["datasets"]);
        xLabel = p.props["xLabel"].isString() ? std::optional<juce::String> (p.props["xLabel"].toString()) : std::nullopt;
        yLabel = p.props["yLabel"].isString() ? std::optional<juce::String> (p.props["yLabel"].toString()) : std::nullopt;

        // The base wants one row per plottable point (so "no data" and a stale hover are decided the same way as in every chart)
        // and one series per dataset (the legend, the hidden set and the palette).
        ChartData d;

        for (const auto& s : sets)
        {
            d.series.push_back (s.name);
            d.values.emplace_back();

            for (size_t i = 0; i < s.points.size(); ++i)
                d.categories.emplace_back();
        }

        setAxisTitles (xLabel.value_or (juce::String()), yLabel.value_or (juce::String()));
        setCardSlot (ctx.cardSlot);
        setData (std::move (d));

        // The base keeps the flat index, which moves when an earlier dataset gains or loses a point: put the hover back on the same dot, or drop it.
        if (hoveredBefore.first >= 0)
        {
            const auto [s, i] = hoveredBefore;
            setHoverTarget (s < (int) sets.size() && i < (int) sets[(size_t) s].points.size() ? HoverTarget { flatIndex (s, i), s } : HoverTarget {});
        }

        repaint();
    }

    void ScatterChart::setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children)
    {
        remountSlot (*this, parts, children);

        for (auto& part : parts)
            if (part != nullptr)
                part->setVisible (false);   // a ScatterSeries draws nothing
    }

    //==================================================================================================================
    ScatterChart::Geometry ScatterChart::geometryIn (juce::Rectangle<float> plot) const
    {
        ++geometryCount;
        double xLo = std::numeric_limits<double>::infinity(), xHi = -xLo, yLo = xLo, yHi = -xLo;

        for (const auto& s : sets)          // every dataset, hidden or not (orchestrator :111-132)
            for (const auto& p : s.points)
            {
                xLo = std::min (xLo, p.x);
                xHi = std::max (xHi, p.x);
                yLo = std::min (yLo, p.y);
                yHi = std::max (yHi, p.y);
            }

        if (! std::isfinite (xLo))          // nothing plottable: both axes fall back to 0..100
            xLo = yLo = 0.0, xHi = yHi = 100.0;

        const auto yDomain = LinearScale { { yLo, yHi }, { 0.0, 1.0 } }.nice();
        std::vector<juce::String> labels;

        for (auto t : yDomain.ticks())      // measureYAxisWidth over scaleLinear().domain().nice().ticks() (:135-140)
            labels.push_back (formatTick (t));

        Geometry g;
        g.yAxisWidth = (float) yAxisWidth (labels, chartLabelFont());
        const auto innerH = std::max (0.0f, plot.getHeight() - xAxisHeight);
        const auto width = std::max (0.0f, plot.getWidth() - g.yAxisWidth);
        g.plot = { plot.getX() + g.yAxisWidth, plot.getY(), width, innerH };
        g.x = LinearScale { { xLo, xHi }, { 0.0, (double) width } }.nice();
        g.y = LinearScale { { yLo, yHi }, { (double) innerH, 0.0 } }.nice();
        g.xTicks = g.x.ticks (std::max (2, (int) std::floor (width / (float) minTickSpacing)));
        g.yTicks = g.y.ticks (tickCountFor ((double) innerH));
        return g;
    }

    ScatterChart::Geometry ScatterChart::geometry() const  { return geometryIn (plotBounds()); }

    juce::Point<float> ScatterChart::dotCentreIn (const Geometry& g, const Point& p)
    {
        return { g.plot.getX() + (float) g.x (p.x), g.plot.getY() + (float) g.y (p.y) };
    }

    juce::Point<float> ScatterChart::dotCentre (int set, int point) const
    {
        if (set < 0 || set >= (int) sets.size() || point < 0 || point >= (int) sets[(size_t) set].points.size())
            return {};

        return dotCentreIn (geometry(), sets[(size_t) set].points[(size_t) point]);
    }

    int ScatterChart::flatIndex (int set, int point) const
    {
        int offset = 0;

        for (int i = 0; i < set; ++i)
            offset += (int) sets[(size_t) i].points.size();

        return offset + point;
    }

    std::pair<int, int> ScatterChart::pointOf (HoverTarget t) const
    {
        if (! t.valid() || t.series < 0 || t.series >= (int) sets.size())
            return { -1, -1 };

        const auto point = t.index - flatIndex (t.series, 0);
        return point >= 0 && point < (int) sets[(size_t) t.series].points.size() ? std::make_pair (t.series, point) : std::make_pair (-1, -1);
    }

    float ScatterChart::radiusOf (int set, int point) const
    {
        const auto h = hoverTarget();
        return h.valid() && pointOf (h) == std::make_pair (set, point) ? dotRadius * hoverScale : dotRadius;   // ScatterDots.tsx:20
    }

    float ScatterChart::opacityOf (int set) const
    {
        const auto h = hoverTarget();
        return h.valid() && h.series != set ? dimmedOpacity : 1.0f;   // ScatterDots.tsx: hasHover && ! isHoveredDataset ? 0.3 : 1
    }

    //==================================================================================================================
    void ScatterChart::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto& k = theme::themeOf (*this);
        const auto geo = geometryIn (plot);
        const auto area = geo.plot;
        const auto hovered = hoverTarget().valid() ? pointOf (hoverTarget()) : std::make_pair (-1, -1);
        const float dash[] { 3.0f, 3.0f };   // charts.css .openui-scatter-chart-grid line: stroke-dasharray 3 3
        const auto spansNegative = geo.y.domain[0] < 0.0;
        g.setFont (chartLabelFont());

        auto stroked = [&] (juce::Line<float> line, bool solid)
        {
            juce::Path path;
            path.startNewSubPath (line.getStart());
            path.lineTo (line.getEnd());
            g.setColour (k.border);

            if (solid)
                g.strokePath (path, juce::PathStrokeType (1.0f));
            else
            {
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, path, dash, 2);
                g.fillPath (dashed);
            }
        };

        for (auto t : geo.yTicks)
        {
            const auto y = std::round (area.getY() + (float) geo.y (t)) + 0.5f;
            stroked ({ area.getX(), y, area.getRight(), y }, spansNegative && std::fpclassify (t) == FP_ZERO);   // Grid.tsx: solid zero line
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText (formatTick (t), juce::Rectangle<float> (plot.getX(), y - frameLine / 2.0f, geo.yAxisWidth - 8.0f, frameLine),
                        juce::Justification::centredRight, false);   // YAxis.tsx: anchor end at width - 8
        }

        for (auto t : geo.xTicks)
        {
            const auto x = std::round (area.getX() + (float) geo.x (t)) + 0.5f;
            stroked ({ x, area.getY(), x, area.getBottom() }, false);
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText (formatTick (t), juce::Rectangle<float> (x - (float) minTickSpacing / 2.0f, area.getBottom(), (float) minTickSpacing, xAxisHeight),
                        juce::Justification::centred, false);   // NumericXAxis.tsx: centred in the band
        }

        g.setColour (theme::secondaryInkOf (*this));

        if (yLabel && yLabel->isNotEmpty())   // titles above and below the chart, as for every chart here (R-C7, R-C26)
            g.drawText (*yLabel, juce::Rectangle<float> (0.0f, plot.getY() - 10.0f - frameYTitleBlock, plot.getRight(), frameLine), juce::Justification::centredLeft, true);

        if (xLabel && xLabel->isNotEmpty())
            g.drawText (*xLabel, juce::Rectangle<float> (area.getX(), plot.getBottom() + 4.0f, area.getWidth(), frameLine), juce::Justification::centred, true);

        for (int s = 0; s < (int) sets.size(); ++s)
        {
            if (isHidden (s))
                continue;

            const bool dim = opacityOf (s) < 1.0f;

            // ScatterDots.tsx:46, 62-65: the opacity is set on each dot, so dots that overlap still stack; one layer per dot does the same.
            for (int i = 0; i < (int) sets[(size_t) s].points.size(); ++i)
            {
                if (dim)
                    g.beginTransparencyLayer (dimmedOpacity);   // fill-opacity and stroke-opacity together

                drawMarker (g, dotCentreIn (geo, sets[(size_t) s].points[(size_t) i]), s, hovered == std::make_pair (s, i) ? dotRadius * hoverScale : dotRadius, ringWidth);

                if (dim)
                    g.endTransparencyLayer();
            }
        }
    }

    HoverTarget ScatterChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto geo = geometryIn (plot);
        const auto area = geo.plot;

        if (p.x < area.getX() || p.x > area.getRight() || p.y < area.getY() || p.y > area.getBottom())
            return {};   // the mouse handlers sit on the plot group only

        HoverTarget best;
        float bestDistance = snapRadius;

        for (int s = 0; s < (int) sets.size(); ++s)
        {
            if (isHidden (s))
                continue;

            for (int i = 0; i < (int) sets[(size_t) s].points.size(); ++i)
            {
                const auto d = p.getDistanceFrom (dotCentreIn (geo, sets[(size_t) s].points[(size_t) i]));

                if (d <= bestDistance && (! best.valid() || d < bestDistance))
                {
                    bestDistance = d;
                    best = { flatIndex (s, i), s };
                }
            }
        }

        return best;
    }

    juce::String ScatterChart::tooltipTitle (HoverTarget t) const
    {
        const auto [s, i] = pointOf (t);
        return s < 0 ? juce::String() : sets[(size_t) s].name;
    }

    std::vector<TooltipItem> ScatterChart::tooltipItems (HoverTarget t) const
    {
        const auto [s, i] = pointOf (t);

        if (s < 0)
            return {};

        const auto& p = sets[(size_t) s].points[(size_t) i];
        return { { scLabel (xLabel, "X"), formatTooltipValue (p.x), s }, { scLabel (yLabel, "Y"), formatTooltipValue (p.y), s } };
    }

    std::vector<LegendEntry> ScatterChart::legendEntries() const
    {
        std::vector<LegendEntry> out;

        for (const auto& s : sets)
            out.push_back ({ s.name, {} });

        return out;
    }

    //==================================================================================================================
    void registerScatterCharts (ComponentRegistry& registry)
    {
        auto chart = standardComponent ("ScatterChart", { "datasets" }, [] { return std::make_unique<ScatterChart>(); });
        chart.slotValuesForUpdates = true;
        registry.add (std::move (chart));
        registry.add (standardComponent ("ScatterSeries", juce::StringArray(), [] { return std::make_unique<ScatterDataPart>(); }));
        registry.add (standardComponent ("Point", juce::StringArray(), [] { return std::make_unique<ScatterDataPart>(); }));
    }
}
