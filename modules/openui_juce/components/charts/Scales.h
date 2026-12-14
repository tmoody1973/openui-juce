#pragma once

#include <array>
#include <vector>

// d3-scale 4.0.3 / d3-array 3.2.5 ports for the chart family (Milestone 5, Track 1). No JUCE types: the numbers must match d3
// to 1e-9 against tests/render_tests/charts/d3-vectors.json, which tools/chart-vectors/make-vectors.mjs writes from d3 itself.
namespace openui::render::charts
{
    /** d3-array tickIncrement (d3-array.mjs:590-631): positive is the step, negative is -1/step. NaN when the span is not finite. */
    double tickIncrement (double start, double stop, double count);

    /** d3-array ticks (d3-array.mjs:604): "nice" values in [start, stop], in the direction of the arguments. */
    std::vector<double> ticks (double start, double stop, double count);

    /** d3.scaleLinear with a two-value domain and range, no clamp (d3-scale.mjs:335-397). */
    struct LinearScale
    {
        std::array<double, 2> domain { 0.0, 1.0 };
        std::array<double, 2> range { 0.0, 1.0 };

        double operator() (double x) const;
        double invert (double y) const;
        std::vector<double> ticks (int count = 10) const;

        /** d3 scale.nice (d3-scale.mjs:348): returns a copy whose domain is rounded outwards to tick boundaries. */
        LinearScale nice (int count = 10) const;
    };

    /** d3.scaleBand over the integer domain 0..count-1 (d3-scale.mjs:79-157). */
    struct BandScale
    {
        int count = 0;
        std::array<double, 2> range { 0.0, 1.0 };
        double paddingInner = 0.0;
        double paddingOuter = 0.0;
        double align = 0.5;

        double bandwidth() const;
        double step() const;
        /** Start of band `index`; NaN when the index is outside the domain (d3 returns undefined). */
        double operator() (int index) const;
    };

    /** d3.scalePoint: a band scale with paddingInner 1 and `padding` as the outer padding (d3-scale.mjs:159-173). */
    struct PointScale
    {
        int count = 0;
        std::array<double, 2> range { 0.0, 1.0 };
        double padding = 0.0;
        double align = 0.5;

        double step() const;
        double operator() (int index) const;
    };
}
