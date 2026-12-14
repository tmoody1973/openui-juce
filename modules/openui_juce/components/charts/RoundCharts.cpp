#include "RoundCharts.h"
#include "ChartFrameParts.h"

#include <algorithm>
#include <cmath>

// RadarChart, PieChart, RadialChart, SingleStackedBarChart and Slice. Every number cites the reference source
// (@openuidev/react-ui src/components/Charts, d3-shape 3.2.1); docs/plans/m5-rulings-charts.md R-C19 onwards records where the
// source and the research notes disagree and what is our own.
namespace openui::render::charts
{
    using namespace frameparts;

    namespace
    {
        constexpr double rndPi = 3.14159265358979323846;

        /** Slice: data only, as Series is (BarCharts.cpp). It draws nothing; the chart that mounts it hides it and reads its
            category and value from its own `labels` prop. */
        class RoundSlicePart final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };

        /** polarUtils.ts getSliceStyle: every mark but the hovered one is dimmed while one is hovered. */
        float rndOpacity (const HoverTarget& hover, int entry, float dimmed)
        {
            return hover.valid() && hover.index != entry ? dimmed : 1.0f;
        }

        juce::Path rndTranslated (juce::Path path, juce::Point<float> by)
        {
            path.applyTransform (juce::AffineTransform::translation (by.x, by.y));
            return path;
        }

        double rndSpan (const ArcSpec& s)  { return s.endAngle - s.startAngle; }

        /** PieSlices.tsx:22-25: 8 px along the bisector, none for a full circle. */
        juce::Point<float> rndLift (const ArcSpec& band)
        {
            if (rndSpan (band) >= 2.0 * rndPi - 1.0e-9)
                return {};

            const auto mid = (band.startAngle + band.endAngle) / 2.0;
            return { PieChart::hoverLift * (float) std::sin (mid), -PieChart::hoverLift * (float) std::cos (mid) };
        }

    }

    /** labelWrap.ts wrapLabelLines: whitespace breaks, a word wider than the room cut by character, the last kept line
        ends in an ellipsis when text is left over. One line is truncateToWidth. */
    juce::StringArray rndWrap (const juce::String& text, float room, int maxLines, const juce::Font& font)
    {
        if (maxLines <= 1)
            return { truncateToWidth (text, room, font) };

        juce::StringArray words;
        words.addTokens (text, " \t\r\n", "");
        words.removeEmptyStrings();
        std::vector<juce::String> lines;
        juce::String current;

        const auto flush = [&]
        {
            if (current.isNotEmpty())
                lines.push_back (current);

            current = {};
        };

        for (auto word : words)
        {
            for (;;)
            {
                const auto candidate = current.isEmpty() ? word : current + " " + word;

                if (frameTextWidth (font, candidate) <= room)
                {
                    current = candidate;
                    break;
                }

                if (current.isNotEmpty())
                {
                    flush();
                    continue;
                }

                int lo = 1, hi = word.length();   // the longest prefix that fits, at least one character; width only grows with length

                while (lo < hi)
                {
                    const int mid = (lo + hi + 1) / 2;

                    if (frameTextWidth (font, word.substring (0, mid)) > room)
                        hi = mid - 1;
                    else
                        lo = mid;
                }

                const int n = lo;

                lines.push_back (word.substring (0, n));
                word = word.substring (n);

                if (word.isEmpty())
                    break;
            }
        }

        flush();

        if ((int) lines.size() > maxLines)
        {
            juce::String rest;

            for (size_t i = (size_t) maxLines - 1; i < lines.size(); ++i)
                rest += (rest.isEmpty() ? "" : " ") + lines[i];

            lines.resize ((size_t) maxLines);
            lines.back() = truncateToWidth (rest, room, font);   // the ellipsis on the last kept line
        }

        juce::StringArray out;

        for (const auto& line : lines)
            out.add (line);

        return out;
    }

    //==================================================================================================================
    // SliceFrame

    SliceFrame::SliceFrame (bool sortDescending) : sorted (sortDescending)
    {
        legendStyle = LegendStyle::stacked;   // the wrappers pass legendVariant "stacked" (Pie, Radial); the single bar sets row
        cartesian = false;
    }

    std::vector<int> SliceFrame::visibleSlices() const
    {
        std::vector<int> out;

        for (int i = 0; i < (int) rows.size(); ++i)
            if (! isHiddenName (rows[(size_t) i].label))
                out.push_back (i);

        return out;
    }

    SliceFrame::Totals SliceFrame::totals() const
    {
        ++totalsCount;
        Totals t;

        for (const auto& row : rows)
            if (row.raw && ! isHiddenName (row.label))
            {
                t.clamped += std::max (0.0, row.value);   // R-C21: a negative value counts as 0
                t.raw += row.value;
            }

        return t;
    }

    double SliceFrame::visibleTotal() const  { return totals().clamped; }

    juce::String SliceFrame::legendValueIn (int entry, const Totals& t) const
    {
        if (entry < 0 || entry >= (int) rows.size())
            return {};

        const auto& row = rows[(size_t) entry];

        if (! row.raw)
            return missingValueLabel();

        if (! sorted)   // the single bar's DefaultLegend shows each segment's share, which segmentedBarGeometry.ts:25-28 clamps
            return juce::String (t.clamped > 0.0 ? std::max (0.0, row.value) / t.clamped * 100.0 : 0.0, 1) + "%";

        // StackedLegendView.tsx:95-97 sums the raw values, negatives and all, and formatStackedValue (stackedLegendLayout.ts:28)
        // is value / total, so a negative value shows a negative share. The wedge angle is clamped separately (R-C21).
        return juce::String (t.raw > 0.0 ? row.value / t.raw * 100.0 : 0.0, 1) + "%";
    }

    juce::String SliceFrame::legendValue (int entry) const  { return legendValueIn (entry, totals()); }

    void SliceFrame::readRows (const juce::var& labels, const juce::var& values)
    {
        const auto labelList = asArray (labels), valueList = asArray (values);
        std::vector<SliceRow> out;

        if (! labelList.isEmpty() && ! valueList.isEmpty())
        {
            // the new form (genui-lib/Charts/PieChart.ts): a label and a number each, a value that is not a number is 0
            for (int i = 0; i < labelList.size(); ++i)
            {
                const auto v = i < valueList.size() ? valueList[i] : juce::var();
                const auto isNumber = (v.isInt() || v.isInt64() || v.isDouble()) && std::isfinite ((double) v);
                const auto n = isNumber ? (double) v : 0.0;
                out.push_back ({ labelList[i].toString(), n, n });
            }
        }
        else
        {
            // the legacy form: Slice elements, whose value may be missing (helpers.ts buildSliceData)
            for (const auto& item : labelList)
            {
                if (lang::asComponent (item) == nullptr)   // helpers.ts:64-69 buildSliceData filters on nothing else
                    continue;

                const auto raw = toChartNumber (item["value"]);
                out.push_back ({ item["category"].toString(), raw, raw.value_or (0.0) });
            }
        }

        if (sorted)   // utils/polarUtils.ts sortByValueDescending: stable
            std::stable_sort (out.begin(), out.end(), [] (const SliceRow& a, const SliceRow& b) { return a.value > b.value; });

        rows = std::move (out);
    }

    void SliceFrame::update (const ComponentProps& p, const RenderContext& ctx)
    {
        setCardSlot (ctx.cardSlot);
        readRows (p.props["labels"], p.props["values"]);   // before setData: the legend entries are the rows
        ChartData d;
        d.series = { "value" };
        d.values.resize (1);

        for (const auto& row : rows)
        {
            d.categories.push_back (row.label);
            d.values[0].push_back (row.raw);
        }

        setData (std::move (d));
        repaint();
    }

    std::vector<LegendEntry> SliceFrame::legendEntries() const
    {
        countLegendBuild();
        const auto t = totals();   // once for the legend: each row's share is taken of the same totals
        std::vector<LegendEntry> out;
        out.reserve (rows.size());

        for (int i = 0; i < (int) rows.size(); ++i)
            out.push_back ({ rows[(size_t) i].label, legendValueIn (i, t) });

        return out;
    }

    juce::String SliceFrame::tooltipTitle (HoverTarget t) const
    {
        return t.index >= 0 && t.index < (int) rows.size() ? rows[(size_t) t.index].label : juce::String();
    }

    std::vector<TooltipItem> SliceFrame::tooltipItems (HoverTarget t) const
    {
        if (t.index < 0 || t.index >= (int) rows.size())
            return {};

        const auto& row = rows[(size_t) t.index];
        return { { row.label, row.raw ? formatTooltipValue (row.value) : missingValueLabel(), t.index } };
    }

    //==================================================================================================================
    // PieChart

    PieChart::PieChart() : SliceFrame (true) {}

    void PieChart::update (const ComponentProps& p, const RenderContext& ctx)
    {
        donut = p.props["variant"].toString() == "donut";
        semi = p.props["appearance"].toString() == "semiCircular";
        SliceFrame::update (p, ctx);
    }

    PieChart::Geometry PieChart::geometryIn (juce::Rectangle<float> chart) const
    {
        // useCategoricalChartOrchestrator.ts:90-98: the size is limited by the width and, for a half circle, by twice the height;
        // the svg is size wide and size tall (size / 2 + 10 for a half circle, whose centre sits 10 px above its bottom)
        Geometry g;
        g.size = std::max (150.0f, std::min ({ 500.0f, chart.getWidth(), semi ? chart.getHeight() * 2.0f : chart.getHeight() }));
        const auto svgHeight = semi ? g.size / 2.0f + 10.0f : g.size;
        const auto top = chart.getY() + (chart.getHeight() - svgHeight) / 2.0f;
        g.centre = { chart.getCentreX(), semi ? top + svgHeight - 10.0f : top + svgHeight / 2.0f };
        g.outer = g.size * outerShare;                          // PieChart.tsx:97
        g.inner = donut ? g.outer * donutBandInner : 0.0f;      // :98
        g.hole = g.inner * donutHole;                           // :99
        return g;
    }

    PieChart::Geometry PieChart::geometry() const  { return geometryIn (chartRectOf (plotBounds())); }

    std::vector<PieChart::Wedge> PieChart::wedgesFor (const Geometry& g) const
    {
        const auto shown = visibleSlices();
        std::vector<double> values;

        for (auto i : shown)
            values.push_back (std::max (0.0, slices()[(size_t) i].value));

        PieOptions options;
        options.startAngle = semi ? -rndPi / 2.0 : 0.0;                 // PieChart.tsx:101-102
        options.endAngle = semi ? rndPi / 2.0 : 2.0 * rndPi;
        options.padAngle = donut ? donutPadDegrees * rndPi / 180.0 : 0.0;
        options.sortDescending = false;                                  // pie().sort(null): the rows are sorted already
        const auto arcs = pieLayout (values, options);
        std::vector<Wedge> out;

        for (size_t k = 0; k < shown.size() && k < arcs.size(); ++k)
        {
            Wedge w;
            w.entry = shown[k];
            w.band = arcs[k];
            w.band.innerRadius = g.inner;
            w.band.outerRadius = g.outer;
            w.band.padRadius = donut ? g.outer : 0.0;
            w.track = w.band;
            w.track.innerRadius = g.hole;
            w.track.outerRadius = g.inner;
            w.hit = w.band;
            w.hit.innerRadius = donut ? g.hole : 0.0;
            out.push_back (w);
        }

        return out;
    }

    juce::Path PieChart::pathAt (const ArcSpec& spec, const Geometry& g) const
    {
        if (rndSpan (spec) <= 1.0e-9 || spec.outerRadius <= spec.innerRadius)
            return {};

        return rndTranslated (arcPath (spec), g.centre);
    }

    juce::Path PieChart::slicePath (int entry) const
    {
        const auto g = geometry();

        for (const auto& w : wedgesFor (g))
            if (w.entry == entry)
                return pathAt (w.band, g);

        return {};
    }

    juce::Path PieChart::trackPath (int entry) const
    {
        const auto g = geometry();

        if (donut)
            for (const auto& w : wedgesFor (g))
                if (w.entry == entry)
                    return pathAt (w.track, g);

        return {};
    }

    juce::Path PieChart::hitPath (int entry) const
    {
        const auto g = geometry();

        for (const auto& w : wedgesFor (g))
            if (w.entry == entry)
                return pathAt (w.hit, g);

        return {};
    }

    juce::Point<float> PieChart::liftOf (int entry) const
    {
        if (entry < 0 || hoverTarget().index != entry)
            return {};

        for (const auto& w : wedgesFor (geometry()))
            if (w.entry == entry)
                return rndLift (w.band);

        return {};
    }

    float PieChart::opacityOf (int entry) const  { return rndOpacity (hoverTarget(), entry, dimmedOpacity); }

    void PieChart::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto geo = geometryIn (chartRectOf (plot));
        const auto& k = theme::themeOf (*this);

        const auto wedges = wedgesFor (geo);

        const auto drawWedge = [&] (const auto& w, float opacity)
        {
            // PieSlices.tsx:198-212: the track and the band share one translated <g>, and getSliceStyle brightens both
            const bool hovered = hoverTarget().index == w.entry;
            const auto lift = hovered ? rndLift (w.band) : juce::Point<float>();
            const auto brightness = hovered ? frameHoverBrightness : 1.0f;

            if (donut)
            {
                g.setColour (frameBrightened (k.ground, brightness).withMultipliedAlpha (opacity));   // the reference's "sunk" fill; we have no such token (R-C25)
                g.fillPath (rndTranslated (pathAt (w.track, geo), lift));
            }

            fillSeries (g, rndTranslated (pathAt (w.band, geo), lift), w.entry, brightness, opacity);
        };

        // getSliceStyle's opacity goes into the colours: the track and the band of one slice sit side by side and no two slices
        // overlap, so the result is what a transparency layer gave, without an offscreen image per dimmed slice (R-C32). In high
        // contrast a dimmed slice with a pattern shares one layer instead: the pattern drawn at alpha over a fill already at alpha
        // keeps alpha squared of its contrast, a layer keeps alpha (N-1).
        const auto layered = [&] (const auto& w) { return k.highContrast && opacityOf (w.entry) < 1.0f && ! markIsPlain (w.entry); };
        const bool anyLayered = std::any_of (wedges.begin(), wedges.end(), layered);

        if (anyLayered)
        {
            g.beginTransparencyLayer (dimmedOpacity);

            for (const auto& w : wedges)
                if (layered (w))
                    drawWedge (w, 1.0f);

            g.endTransparencyLayer();
        }

        for (const auto& w : wedges)
            if (! (anyLayered && layered (w)))
                drawWedge (w, opacityOf (w.entry));
    }

    HoverTarget PieChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto geo = geometryIn (chartRectOf (plot));

        for (const auto& w : wedgesFor (geo))   // the hit area is the base geometry, not the lifted wedge (PieSlices.tsx)
            if (pathAt (w.hit, geo).contains (p.x, p.y))
                return { w.entry, -1 };

        return {};
    }

    //==================================================================================================================
    // RadialChart

    RadialChart::RadialChart() : SliceFrame (true) {}

    RadialChart::Geometry RadialChart::geometryIn (juce::Rectangle<float> chart) const
    {
        Geometry g;
        g.size = std::max (150.0f, std::min ({ 500.0f, chart.getWidth(), chart.getHeight() }));
        g.centre = chart.getCentre();
        g.maxRadius = g.size * maxShare;            // RadialChart.tsx:86
        g.minRadius = g.maxRadius * minShare;       // :87
        const auto shown = (int) visibleSlices().size();
        g.thickness = shown > 0 ? (g.maxRadius - g.minRadius) / (float) shown : 0.0f;   // RadialBars.tsx barThickness
        return g;
    }

    RadialChart::Geometry RadialChart::geometry() const  { return geometryIn (chartRectOf (plotBounds())); }

    RadialChart::Bars RadialChart::barsNow() const
    {
        Bars b;
        b.shown = visibleSlices();

        for (auto i : b.shown)   // RadialChart.tsx: max (visible values, 0)
            b.maxValue = std::max (b.maxValue, slices()[(size_t) i].value);

        return b;
    }

    juce::Path RadialChart::barIn (int entry, const Geometry& g, const Bars& bars) const
    {
        const auto at = std::find (bars.shown.begin(), bars.shown.end(), entry);

        if (at == bars.shown.end())
            return {};

        const auto index = (int) (at - bars.shown.begin());
        const auto sweep = bars.maxValue > 0.0 ? std::max (0.0, slices()[(size_t) entry].value) / bars.maxValue * 2.0 * rndPi : 0.0;

        if (sweep <= 1.0e-9)
            return {};

        ArcSpec spec;
        spec.innerRadius = g.minRadius + (float) index * g.thickness + barGap;   // RadialBars.tsx barInner
        spec.outerRadius = g.minRadius + (float) (index + 1) * g.thickness;      // barOuter
        spec.startAngle = 0.0;
        spec.endAngle = sweep;
        spec.cornerRadius = cornerRadius;
        return spec.outerRadius > spec.innerRadius ? rndTranslated (arcPath (spec), g.centre) : juce::Path();
    }

    juce::Path RadialChart::barPath (int entry) const  { return barIn (entry, geometry(), barsNow()); }

    float RadialChart::opacityOf (int entry) const  { return rndOpacity (hoverTarget(), entry, dimmedOpacity); }

    void RadialChart::paintPlot (juce::Graphics& g, juce::Rectangle<float> plot)
    {
        const auto geo = geometryIn (chartRectOf (plot));
        const auto bars = barsNow();   // once: each bar reads the visible list and its largest value

        const auto& k = theme::themeOf (*this);

        // The bars never overlap, so a dimmed one is drawn at its alpha, not through a layer (R-C32); in high contrast the dimmed
        // patterned ones share one layer so the pattern keeps alpha, not alpha squared, of its contrast (N-1).
        const auto layered = [&] (int i) { return k.highContrast && opacityOf (i) < 1.0f && ! markIsPlain (i); };
        const auto draw = [&] (int i, float alpha)
        {
            fillSeries (g, barIn (i, geo, bars), i, hoverTarget().index == i ? frameHoverBrightness : 1.0f, alpha);   // getSliceStyle: brightness(1.08)
        };
        const bool anyLayered = std::any_of (bars.shown.begin(), bars.shown.end(), layered);

        if (anyLayered)
        {
            g.beginTransparencyLayer (dimmedOpacity);

            for (auto i : bars.shown)
                if (layered (i))
                    draw (i, 1.0f);

            g.endTransparencyLayer();
        }

        for (auto i : bars.shown)
            if (! (anyLayered && layered (i)))
                draw (i, opacityOf (i));
    }

    HoverTarget RadialChart::targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const
    {
        const auto geo = geometryIn (chartRectOf (plot));
        const auto bars = barsNow();

        for (auto i : bars.shown)   // the bar carries the mouse handlers (RadialBars.tsx): its own shape is the hit area
            if (barIn (i, geo, bars).contains (p.x, p.y))
                return { i, -1 };

        return {};
    }

    //==================================================================================================================
    // Registration

    void registerRoundCharts (ComponentRegistry& registry)
    {
        // `series` (Radar) is a slot, so the Series parts are mounted and hidden by the chart; slotValuesForUpdates keeps the
        // raw value in the props, which is what the chart reads. Series itself is registered with the bar charts. The slice
        // charts take `labels` and `values` as plain arrays (R-C20), so they have no slot and Slice is a data-only part.
        auto radar = standardComponent ("RadarChart", { "series" }, [] { return std::make_unique<RadarChart>(); });
        radar.slotValuesForUpdates = true;
        registry.add (std::move (radar));

        registry.add (standardComponent ("PieChart", juce::StringArray(), [] { return std::make_unique<PieChart>(); }));
        registry.add (standardComponent ("RadialChart", juce::StringArray(), [] { return std::make_unique<RadialChart>(); }));
        registry.add (standardComponent ("SingleStackedBarChart", juce::StringArray(), [] { return std::make_unique<SingleStackedBarChart>(); }));
        registry.add (standardComponent ("Slice", juce::StringArray(), [] { return std::make_unique<RoundSlicePart>(); }));
    }
}
