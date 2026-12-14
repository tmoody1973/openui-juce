#pragma once

#include <vector>

#include "../Standard.h"

// d3-shape 3.2.1 ports (Milestone 5, Track 1): line curves, arc and pie. Paths match d3's SVG output to 0.01 px
// (tests/render_tests/charts/d3-vectors.json). Arcs are emitted as fine polylines because juce::Path has no arc segment.
namespace openui::render::charts
{
    enum class Curve { linear, monotoneX, step };

    /** A point that breaks the line: either coordinate is NaN (d3's `defined` returning false). */
    juce::Point<double> nullPoint();
    bool isNullPoint (juce::Point<double> p);

    /** d3.line().curve(...) (d3-shape.mjs:362, linear 322, monotoneX 1702, step 1838). A lone point closes as "M x,y Z" like d3. */
    juce::Path linePath (const std::vector<juce::Point<double>>& points, Curve curve);

    /** Angles in radians clockwise from 12 o'clock; centred on the origin (d3-shape.mjs:121). */
    struct ArcSpec
    {
        double innerRadius = 0.0, outerRadius = 0.0, startAngle = 0.0, endAngle = 0.0, padAngle = 0.0, cornerRadius = 0.0;
        double padRadius = 0.0;   ///< d3's padRadius; 0 is its default, null (sqrt (r0 * r0 + r1 * r1))
    };

    juce::Path arcPath (const ArcSpec& spec);

    struct PieOptions
    {
        double startAngle = 0.0;
        double endAngle = 6.283185307179586;
        double padAngle = 0.0;
        bool sortDescending = true;   ///< d3's default; false keeps data order
    };

    /** d3.pie (d3-shape.mjs:529): one ArcSpec per value, in data order, radii left at 0. Slices are laid out largest first. */
    std::vector<ArcSpec> pieLayout (const std::vector<double>& values, PieOptions options = {});
}
