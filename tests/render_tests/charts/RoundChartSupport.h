#pragma once
#include "ChartTestSupport.h"
#include "../FormTestHarness.h"
#include <openui_juce/components/charts/RoundCharts.h>
#include <cmath>

// Helpers shared by the round chart tests (task 1.5, MOO-949). Every number in those tests is worked out from the reference's formulas, not read back from the chart.
namespace roundtest
{
    inline constexpr double rcPi = 3.14159265358979323846;

    inline juce::var rcStrings (std::initializer_list<const char*> items)
    {
        juce::Array<juce::var> a;

        for (auto* s : items)
            a.add (juce::String (s));

        return a;
    }

    inline juce::var rcNumbers (std::initializer_list<double> items)
    {
        juce::Array<juce::var> a;

        for (auto v : items)
            a.add (v);

        return a;
    }

    inline juce::var rcSlice (const juce::String& label, juce::var value)
    {
        auto* c = new lang::ComponentValue ("Slice", label);
        c->setProperty ("category", label);
        c->setProperty ("value", value);
        return juce::var (c);
    }

    inline juce::var rcProps (juce::var labels, juce::var values, const juce::String& variant = {}, const juce::String& appearance = {})
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("labels", labels);
        o->setProperty ("values", values);

        if (variant.isNotEmpty())
            o->setProperty ("variant", variant);

        if (appearance.isNotEmpty())
            o->setProperty ("appearance", appearance);

        return juce::var (o);
    }

    template <typename Chart>
    std::unique_ptr<Chart> rcBuild (const juce::var& props, int width)
    {
        auto chart = std::make_unique<Chart>();
        chart->update ({ props, {} }, RenderContext {});
        chart->setSize (width, chart->getPreferredHeight (width));
        return chart;
    }

    /** The point `radius` from `centre` at `degrees` clockwise from 12 o'clock (d3's angle convention). */
    inline juce::Point<float> rcAt (juce::Point<float> centre, double radius, double degrees)
    {
        const auto a = degrees * rcPi / 180.0;
        return { centre.x + (float) (radius * std::sin (a)), centre.y - (float) (radius * std::cos (a)) };
    }

    inline double rcDistance (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue());
    }

    /** How far the strongest pixel in the 1 px probes differs from `ground`. */
    inline double rcStrength (const juce::Image& img, const std::vector<juce::Point<int>>& probes, juce::Colour ground)
    {
        double best = 0.0;

        for (auto q : probes)
            best = std::max (best, rcDistance (img.getPixelAt (q.x, q.y), ground));

        return best;
    }

    inline float rcTextWidth (const juce::String& s)  { return juce::GlyphArrangement::getStringWidth (chartLabelFont(), s); }
}

using namespace roundtest;
