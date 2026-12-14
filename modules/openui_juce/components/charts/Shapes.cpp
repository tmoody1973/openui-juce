#include "Shapes.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace openui::render::charts
{
    namespace
    {
        constexpr double shapeNaN = std::numeric_limits<double>::quiet_NaN();
        constexpr double epsilon = 1e-12;                                  // d3-shape.mjs:18
        constexpr double pi = 3.14159265358979323846, halfPi = pi / 2, tau = 2 * pi;
        bool shapeIsZero (double v) { return std::fpclassify (v) == FP_ZERO; }   // JS `v === 0` without -Wfloat-equal; NaN is not zero
        bool shapeEq (double a, double b) { return ! std::islessgreater (a, b) && ! std::isnan (a) && ! std::isnan (b); }

        constexpr double pathEpsilon = 1e-6;                               // d3-path epsilon
        constexpr double arcStep = 0.005;                                  // radians per polyline segment; 5e-4 px chord error and 1e-6 relative length error at r = 150

        double acosClamped (double x)  { return x > 1 ? 0 : x < -1 ? pi : std::acos (x); }
        double asinClamped (double x)  { return x >= 1 ? halfPi : x <= -1 ? -halfPi : std::asin (x); }

        /** The d3-path calls the ports make, backed by a juce::Path. */
        struct Ctx
        {
            juce::Path& path;
            bool hasCurrent = false;
            double cx = 0, cy = 0;

            static juce::Point<float> f (double x, double y)  { return { (float) x, (float) y }; }

            void moveTo (double x, double y)    { path.startNewSubPath (f (x, y)); hasCurrent = true; cx = x; cy = y; }
            void lineTo (double x, double y)    { path.lineTo (f (x, y)); cx = x; cy = y; }
            void cubicTo (double x1, double y1, double x2, double y2, double x, double y)
            {
                path.cubicTo (f (x1, y1), f (x2, y2), f (x, y));
                cx = x; cy = y;
            }
            void closePath()  { path.closeSubPath(); }

            /** d3-path arc: a line (or move) to the start, then the sweep from a0 to a1; screen angles from +x, y down. */
            void arc (double x, double y, double r, double a0, double a1, bool ccw)
            {
                const double x0 = x + r * std::cos (a0), y0 = y + r * std::sin (a0);
                if (! hasCurrent)                                                    moveTo (x0, y0);
                else if (std::abs (cx - x0) > pathEpsilon || std::abs (cy - y0) > pathEpsilon)  lineTo (x0, y0);
                if (! (r > 0))
                    return;

                double da = ccw ? a0 - a1 : a1 - a0;
                if (da < 0)
                    da = std::fmod (da, tau) + tau;
                if (da > tau - pathEpsilon)
                    da = tau;
                else if (! (da > pathEpsilon))
                    return;

                const int n = std::max (2, (int) std::ceil (da / arcStep));
                const double dir = ccw ? -1.0 : 1.0;
                for (int i = 1; i <= n; ++i)
                {
                    const double a = a0 + dir * da * i / n;
                    lineTo (x + r * std::cos (a), y + r * std::sin (a));
                }
            }
        };

        // ---- curves; each takes one run of defined points (d3 lineStart ... lineEnd)

        void linearRun (Ctx& c, const std::vector<juce::Point<double>>& run)
        {
            for (size_t i = 0; i < run.size(); ++i)
                i == 0 ? c.moveTo (run[i].x, run[i].y) : c.lineTo (run[i].x, run[i].y);
            if (run.size() == 1)
                c.closePath();
        }

        void stepRun (Ctx& c, const std::vector<juce::Point<double>>& run)   // d3 curveStep, t = 0.5
        {
            const double t = 0.5;
            for (size_t i = 0; i < run.size(); ++i)
            {
                if (i == 0) { c.moveTo (run[0].x, run[0].y); continue; }
                const double x1 = run[i - 1].x * (1 - t) + run[i].x * t;
                c.lineTo (x1, run[i - 1].y);
                c.lineTo (x1, run[i].y);
            }
            if (run.size() >= 2)
                c.lineTo (run.back().x, run.back().y);   // 0 < t < 1 and point === 2 (d3-shape.mjs:1855)
            if (run.size() == 1)
                c.closePath();
        }

        // d3 curveMonotoneX (d3-shape.mjs:1664-1743), Steffen's monotone cubic.
        double jsMin3 (double a, double b, double c)
        {
            if (std::isnan (a) || std::isnan (b) || std::isnan (c))
                return shapeNaN;
            return std::min ({ a, b, c });
        }

        double sgn (double x)  { return x < 0 ? -1 : 1; }

        struct Mono
        {
            Ctx& c;
            double x0 = shapeNaN, y0 = shapeNaN, x1 = shapeNaN, y1 = shapeNaN, t0 = shapeNaN;
            int count = 0;

            static double divisor (double h, double other)   // JS: h || other < 0 && -0
            {
                return (! shapeIsZero (h) && ! std::isnan (h)) ? h : (other < 0 ? -0.0 : 0.0);
            }

            double slope3 (double x2, double y2) const
            {
                const double h0 = x1 - x0, h1 = x2 - x1;
                const double s0 = (y1 - y0) / divisor (h0, h1), s1 = (y2 - y1) / divisor (h1, h0);
                const double p = (s0 * h1 + s1 * h0) / (h0 + h1);
                const double v = (sgn (s0) + sgn (s1)) * jsMin3 (std::abs (s0), std::abs (s1), 0.5 * std::abs (p));
                return (shapeIsZero (v) || std::isnan (v)) ? 0.0 : v;   // JS `|| 0`
            }

            double slope2 (double t) const
            {
                const double h = x1 - x0;
                return ! shapeIsZero (h) && ! std::isnan (h) ? (3 * (y1 - y0) / h - t) / 2 : t;
            }

            void bezier (double ta, double tb) const
            {
                const double dx = (x1 - x0) / 3;
                c.cubicTo (x0 + dx, y0 + dx * ta, x1 - dx, y1 - dx * tb, x1, y1);
            }

            void point (double x, double y)
            {
                double t1 = shapeNaN;
                if (shapeEq (x, x1) && shapeEq (y, y1))
                    return;   // ignore coincident points
                switch (count)
                {
                    case 0:  count = 1; c.moveTo (x, y); break;
                    case 1:  count = 2; break;
                    case 2:  count = 3; t1 = slope3 (x, y); bezier (slope2 (t1), t1); break;
                    default: t1 = slope3 (x, y); bezier (t0, t1); break;
                }
                x0 = x1; x1 = x;
                y0 = y1; y1 = y;
                t0 = t1;
            }

            void end()
            {
                if (count == 2)       c.lineTo (x1, y1);
                else if (count == 3)  bezier (t0, slope2 (t0));
                if (count == 1)       c.closePath();
            }
        };

        void monotoneRun (Ctx& c, const std::vector<juce::Point<double>>& run)
        {
            Mono m { c };
            for (auto& p : run)
                m.point (p.x, p.y);
            m.end();
        }

        // ---- arc (d3-shape.mjs:69-271)

        bool intersect (double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, double& ox, double& oy)
        {
            const double x10 = x1 - x0, y10 = y1 - y0, x32 = x3 - x2, y32 = y3 - y2;
            double t = y32 * x10 - x32 * y10;
            if (t * t < epsilon)
                return false;
            t = (x32 * (y0 - y2) - y32 * (x0 - x2)) / t;
            ox = x0 + t * x10;
            oy = y0 + t * y10;
            return true;
        }

        struct Tangents { double cx, cy, x01, y01, x11, y11; };

        Tangents cornerTangents (double x0, double y0, double x1, double y1, double r1, double rc, bool cw)
        {
            const double x01 = x0 - x1, y01 = y0 - y1;
            const double lo = (cw ? rc : -rc) / std::sqrt (x01 * x01 + y01 * y01);
            const double ox = lo * y01, oy = -lo * x01;
            const double x11 = x0 + ox, y11 = y0 + oy, x10 = x1 + ox, y10 = y1 + oy;
            const double x00 = (x11 + x10) / 2, y00 = (y11 + y10) / 2;
            const double dx = x10 - x11, dy = y10 - y11, d2 = dx * dx + dy * dy;
            const double r = r1 - rc, D = x11 * y10 - x10 * y11;
            const double d = (dy < 0 ? -1 : 1) * std::sqrt (std::max (0.0, r * r * d2 - D * D));
            double cx0 = (D * dy - dx * d) / d2, cy0 = (-D * dx - dy * d) / d2;
            const double cx1 = (D * dy + dx * d) / d2, cy1 = (-D * dx + dy * d) / d2;
            const double dx0 = cx0 - x00, dy0 = cy0 - y00, dx1 = cx1 - x00, dy1 = cy1 - y00;

            if (dx0 * dx0 + dy0 * dy0 > dx1 * dx1 + dy1 * dy1)
                cx0 = cx1, cy0 = cy1;   // the closer of the two intersection points
            return { cx0, cy0, -ox, -oy, cx0 * (r1 / r - 1), cy0 * (r1 / r - 1) };
        }
    }

    juce::Point<double> nullPoint()  { return { shapeNaN, shapeNaN }; }
    bool isNullPoint (juce::Point<double> p)  { return std::isnan (p.x) || std::isnan (p.y); }

    juce::Path linePath (const std::vector<juce::Point<double>>& points, Curve curve)
    {
        juce::Path path;
        Ctx c { path };
        std::vector<juce::Point<double>> run;

        auto flush = [&]
        {
            if (! run.empty())
            {
                curve == Curve::linear ? linearRun (c, run) : curve == Curve::monotoneX ? monotoneRun (c, run) : stepRun (c, run);
                run.clear();
            }
        };

        for (auto& p : points)
            isNullPoint (p) ? flush() : (void) run.push_back (p);
        flush();
        return path;
    }

    juce::Path arcPath (const ArcSpec& spec)
    {
        juce::Path path;
        Ctx c { path };
        double r0 = spec.innerRadius, r1 = spec.outerRadius;
        const double a0 = spec.startAngle - halfPi, a1 = spec.endAngle - halfPi;
        const double da = std::abs (a1 - a0);
        const bool cw = a1 > a0;

        if (r1 < r0)
            std::swap (r0, r1);

        if (! (r1 > epsilon))
        {
            c.moveTo (0, 0);
        }
        else if (da > tau - epsilon)
        {
            c.moveTo (r1 * std::cos (a0), r1 * std::sin (a0));
            c.arc (0, 0, r1, a0, a1, ! cw);
            if (r0 > epsilon)
            {
                c.moveTo (r0 * std::cos (a1), r0 * std::sin (a1));
                c.arc (0, 0, r0, a1, a0, cw);
            }
        }
        else
        {
            double a01 = a0, a11 = a1, a00 = a0, a10 = a1, da0 = da, da1 = da;
            const double ap = spec.padAngle / 2;
            // d3-shape.mjs:173: padRadius when given (PieChart's donut passes its outer radius), else sqrt (r0 * r0 + r1 * r1)
            const double rp = (ap > epsilon) ? (spec.padRadius > 0.0 ? spec.padRadius : std::sqrt (r0 * r0 + r1 * r1)) : 0.0;
            const double rc = std::min (std::abs (r1 - r0) / 2, spec.cornerRadius);
            double rc0 = rc, rc1 = rc;

            if (rp > epsilon)
            {
                double p0 = asinClamped (rp / r0 * std::sin (ap)), p1 = asinClamped (rp / r1 * std::sin (ap));
                if ((da0 -= p0 * 2) > epsilon)  { p0 *= (cw ? 1 : -1); a00 += p0; a10 -= p0; }
                else                            { da0 = 0; a00 = a10 = (a0 + a1) / 2; }
                if ((da1 -= p1 * 2) > epsilon)  { p1 *= (cw ? 1 : -1); a01 += p1; a11 -= p1; }
                else                            { da1 = 0; a01 = a11 = (a0 + a1) / 2; }
            }

            const double x01 = r1 * std::cos (a01), y01 = r1 * std::sin (a01);
            const double x10 = r0 * std::cos (a10), y10 = r0 * std::sin (a10);
            double x11 = 0, y11 = 0, x00 = 0, y00 = 0;

            if (rc > epsilon)
            {
                x11 = r1 * std::cos (a11);  y11 = r1 * std::sin (a11);
                x00 = r0 * std::cos (a00);  y00 = r0 * std::sin (a00);

                if (da < pi)   // restrict the corner radius to the sector; on failure the arc is too small, so drop the corners
                {
                    double ocx = 0, ocy = 0;
                    if (intersect (x01, y01, x00, y00, x11, y11, x10, y10, ocx, ocy))
                    {
                        const double ax = x01 - ocx, ay = y01 - ocy, bx = x11 - ocx, by = y11 - ocy;
                        const double kc = 1 / std::sin (acosClamped ((ax * bx + ay * by) / (std::sqrt (ax * ax + ay * ay) * std::sqrt (bx * bx + by * by))) / 2);
                        const double lc = std::sqrt (ocx * ocx + ocy * ocy);
                        rc0 = std::min (rc, (r0 - lc) / (kc - 1));
                        rc1 = std::min (rc, (r1 - lc) / (kc + 1));
                    }
                    else
                    {
                        rc0 = rc1 = 0;
                    }
                }
            }

            if (! (da1 > epsilon))   // the sector collapsed to a line
            {
                c.moveTo (x01, y01);
            }
            else if (rc1 > epsilon)  // rounded outer corners
            {
                const auto t0 = cornerTangents (x00, y00, x01, y01, r1, rc1, cw);
                const auto t1 = cornerTangents (x11, y11, x10, y10, r1, rc1, cw);
                c.moveTo (t0.cx + t0.x01, t0.cy + t0.y01);

                if (rc1 < rc)
                {
                    c.arc (t0.cx, t0.cy, rc1, std::atan2 (t0.y01, t0.x01), std::atan2 (t1.y01, t1.x01), ! cw);
                }
                else
                {
                    c.arc (t0.cx, t0.cy, rc1, std::atan2 (t0.y01, t0.x01), std::atan2 (t0.y11, t0.x11), ! cw);
                    c.arc (0, 0, r1, std::atan2 (t0.cy + t0.y11, t0.cx + t0.x11), std::atan2 (t1.cy + t1.y11, t1.cx + t1.x11), ! cw);
                    c.arc (t1.cx, t1.cy, rc1, std::atan2 (t1.y11, t1.x11), std::atan2 (t1.y01, t1.x01), ! cw);
                }
            }
            else
            {
                c.moveTo (x01, y01);
                c.arc (0, 0, r1, a01, a11, ! cw);
            }

            if (! (r0 > epsilon) || ! (da0 > epsilon))
            {
                c.lineTo (x10, y10);
            }
            else if (rc0 > epsilon)  // rounded inner corners
            {
                const auto t0 = cornerTangents (x10, y10, x11, y11, r0, -rc0, cw);
                const auto t1 = cornerTangents (x01, y01, x00, y00, r0, -rc0, cw);
                c.lineTo (t0.cx + t0.x01, t0.cy + t0.y01);

                if (rc0 < rc)
                {
                    c.arc (t0.cx, t0.cy, rc0, std::atan2 (t0.y01, t0.x01), std::atan2 (t1.y01, t1.x01), ! cw);
                }
                else
                {
                    c.arc (t0.cx, t0.cy, rc0, std::atan2 (t0.y01, t0.x01), std::atan2 (t0.y11, t0.x11), ! cw);
                    c.arc (0, 0, r0, std::atan2 (t0.cy + t0.y11, t0.cx + t0.x11), std::atan2 (t1.cy + t1.y11, t1.cx + t1.x11), cw);
                    c.arc (t1.cx, t1.cy, rc0, std::atan2 (t1.y11, t1.x11), std::atan2 (t1.y01, t1.x01), ! cw);
                }
            }
            else
            {
                c.arc (0, 0, r0, a10, a00, cw);
            }
        }

        c.closePath();
        return path;
    }

    std::vector<ArcSpec> pieLayout (const std::vector<double>& values, PieOptions o)
    {
        const size_t n = values.size();
        std::vector<ArcSpec> arcs (n);
        std::vector<size_t> index (n);
        double a0 = o.startAngle, sum = 0;
        const double da = std::min (tau, std::max (-tau, o.endAngle - a0));
        const double p = std::min (std::abs (da) / (double) n, o.padAngle);
        const double pa = p * (da < 0 ? -1 : 1);

        for (size_t i = 0; i < n; ++i)
        {
            index[i] = i;
            if (values[i] > 0)
                sum += values[i];
        }
        if (o.sortDescending)   // JS Array.sort is stable; so is this
            std::stable_sort (index.begin(), index.end(), [&] (size_t a, size_t b) { return values[b] < values[a]; });

        const double k = ! shapeIsZero (sum) ? (da - (double) n * pa) / sum : 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const size_t j = index[i];
            const double a1 = a0 + (values[j] > 0 ? values[j] * k : 0.0) + pa;
            arcs[j].startAngle = a0;
            arcs[j].endAngle = a1;
            arcs[j].padAngle = p;
            a0 = a1;
        }
        return arcs;
    }
}
