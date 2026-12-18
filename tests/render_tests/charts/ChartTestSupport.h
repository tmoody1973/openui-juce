#pragma once

#include <algorithm>
#include <cmath>
#include <openui_juce/openui_juce.h>
#include <openui_juce/components/charts/ChartCore.h>
#include <openui_juce/components/charts/ChartFrame.h>

using namespace openui;
using namespace openui::render;
using namespace openui::render::charts;

// Helpers the chart core tests share (ChartCoreTests.cpp, ChartFrameReviewTests.cpp): a small ChartFrame subclass, sample
// data, and offscreen painting and pixel masks.
namespace charttest
{
    inline juce::var ccList (std::initializer_list<juce::var> items)
    {
        juce::Array<juce::var> a;
        for (auto& v : items)
            a.add (v);
        return a;
    }

    inline juce::var ccSeries (const juce::String& name, juce::var values)
    {
        auto* c = new lang::ComponentValue ("Series", name);
        c->setProperty ("category", name);
        c->setProperty ("values", values);
        return juce::var (c);
    }

    inline juce::var ccProps (juce::var labels, juce::var series)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("labels", labels);
        o->setProperty ("series", series);
        return juce::var (o);
    }

    inline bool ccIs (std::optional<double> v, double want)  { return v.has_value() && std::abs (*v - want) < 1e-12; }

    inline bool ccNear (juce::Colour a, juce::Colour b, int tol)
    {
        return std::abs (a.getRed() - b.getRed()) <= tol && std::abs (a.getGreen() - b.getGreen()) <= tol
               && std::abs (a.getBlue() - b.getBlue()) <= tol;
    }

    /** A cartesian chart for the tests: `line` strokes each series through its points, `bar` fills a rect per value. It
        keeps a path and a gradient built from the theme, as a real chart would, to prove lookAndFeelChanged drops them. */
    class CoreTestChart final : public ChartFrame
    {
    public:
        enum class Kind { line, bar };

        explicit CoreTestChart (Kind k = Kind::line, LegendStyle style = LegendStyle::row) : kind (k)
        {
            legendStyle = style;
            compactInCompositeBody = true;
        }

        void update (const ComponentProps& p, const RenderContext& ctx) override  { applyCartesianProps (p, ctx); }

        int drops = 0;
        bool cached = false;
        juce::Colour cachedColour;

        using ChartFrame::categoryCentre;
        using ChartFrame::slotWidth;

    protected:
        void paintPlot (juce::Graphics& g, juce::Rectangle<float> plot) override
        {
            if (! cached)
            {
                cachedPath.clear();
                cachedPath.addRectangle (plot);
                cachedGradient = juce::ColourGradient (seriesColour (0), plot.getTopLeft(), seriesColour (0).withAlpha (0.0f),
                                                       plot.getBottomLeft(), false);
                cachedColour = cachedGradient.getColourAtPosition (0.0);
                cached = true;
            }

            const auto scale = yScale (plot);
            const auto& d = chartData();
            const auto slot = slotWidth (plot);

            for (int s = 0; s < d.seriesCount(); ++s)
            {
                if (isHidden (s))
                    continue;

                juce::Path line;
                bool started = false;

                for (int r = 0; r < d.rows(); ++r)
                {
                    const auto v = d.values[(size_t) s][(size_t) r];
                    if (! v)
                        continue;

                    const auto x = categoryCentre (r, plot);
                    const auto y = (float) scale (*v);

                    if (kind == Kind::bar)
                    {
                        juce::Path bar;
                        const auto w = slot * 0.4f, x0 = x - slot * 0.45f + (float) s * slot * 0.45f;
                        bar.addRectangle (juce::Rectangle<float>::leftTopRightBottom (x0, y, x0 + w, (float) scale (0.0)));
                        fillSeries (g, bar, s);
                        continue;
                    }

                    if (! started)
                        line.startNewSubPath (x, y);
                    else
                        line.lineTo (x, y);
                    started = true;
                }

                if (kind == Kind::line)
                {
                    strokeSeries (g, line, s, 2.0f);

                    if (! markIsPlain (s))
                        for (int r = 0; r < d.rows(); ++r)
                            if (const auto v = d.values[(size_t) s][(size_t) r])
                                drawMarker (g, { categoryCentre (r, plot), (float) scale (*v) }, s, 4.0f);
                }
            }
        }

        HoverTarget targetAt (juce::Point<float> p, juce::Rectangle<float> plot) const override
        {
            if (! plot.contains (p) || chartData().rows() == 0)
                return {};

            return { juce::jlimit (0, chartData().rows() - 1, (int) ((p.x - plot.getX()) / slotWidth (plot))), -1 };
        }

        std::vector<TooltipItem> tooltipItems (HoverTarget t) const override
        {
            std::vector<TooltipItem> items;
            const auto& d = chartData();

            for (int s = 0; s < d.seriesCount(); ++s)
                if (! isHidden (s))
                    items.push_back ({ d.series[(size_t) s], tooltipValueText (d.values[(size_t) s][(size_t) t.index]), s });

            return items;
        }

        void dropThemeCaches() override
        {
            ++drops;
            cached = false;
            cachedPath.clear();
        }

    private:
        Kind kind;
        juce::Path cachedPath;
        juce::ColourGradient cachedGradient;
    };

    /** Paints `c` onto an image filled with the theme's panel, as it sits in a Panel. */
    inline juce::Image ccPaint (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        juce::Graphics g (img);
        g.fillAll (theme::themeOf (c).panel);
        c.paintEntireComponent (g, false);
        return img;
    }

    inline ChartData ccData (int seriesCount, int rows = 3)
    {
        ChartData d;
        for (int r = 0; r < rows; ++r)
            d.categories.push_back ("C" + juce::String (r));
        for (int s = 0; s < seriesCount; ++s)
        {
            d.series.push_back ("Series " + juce::String (s));
            d.values.push_back ({});
            for (int r = 0; r < rows; ++r)
                d.values.back().push_back (10.0 * (s + 1) + r);
        }
        return d;
    }

    /** Which pixels of `area` are not the ground colour: a colour-free picture of a mark. */
    inline std::vector<bool> ccMask (const juce::Image& img, juce::Rectangle<int> area, juce::Colour ground)
    {
        std::vector<bool> m;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                m.push_back (! ccNear (img.getPixelAt (x, y), ground, 40));
        return m;
    }

    inline int ccDiffer (const std::vector<bool>& a, const std::vector<bool>& b)
    {
        int n = 0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
            n += a[i] != b[i] ? 1 : 0;
        return n + (int) std::max (a.size(), b.size()) - (int) std::min (a.size(), b.size());
    }

    /** Counts the transparency layers a paint opens: each one is an offscreen image the size of the clip. */
    struct LayerSpy final : public juce::LowLevelGraphicsSoftwareRenderer
    {
        using juce::LowLevelGraphicsSoftwareRenderer::LowLevelGraphicsSoftwareRenderer;
        void beginTransparencyLayer (float opacity) override
        {
            ++layers;
            juce::LowLevelGraphicsSoftwareRenderer::beginTransparencyLayer (opacity);
        }
        int layers = 0;
    };

    /** Paints `c` through a LayerSpy and returns how many transparency layers that opened. */
    inline int ccLayers (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        LayerSpy spy (img);
        juce::Graphics g (spy);
        c.paintEntireComponent (g, false);
        return spy.layers;
    }
}

using namespace charttest;
