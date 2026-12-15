#include "Scales.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace openui::render::charts
{
    /** IEEE equality without -Wfloat-equal: d3 compares with === and NaN is never equal. */
    static bool scaleEq (double a, double b) { return ! std::islessgreater (a, b) && ! std::isnan (a) && ! std::isnan (b); }

    namespace
    {
        constexpr double qNaN = std::numeric_limits<double>::quiet_NaN();

        /** JS Math.round: halves round towards +infinity (std::round rounds them away from zero). */
        double jsRound (double x)  { return std::floor (x + 0.5); }

        // d3-scale normalize / d3-interpolate interpolateNumber, joined as bimap does for a two-value domain (d3-scale.mjs continuous).
        double normalise (double a, double b, double x)
        {
            const double span = b - a;
            if (span != 0.0 && ! std::isnan (span))
                return (x - a) / span;
            return std::isnan (span) ? qNaN : 0.5;
        }

        double lerp (double a, double b, double t)  { return a * (1.0 - t) + b * t; }

        double bimap (const std::array<double, 2>& from, const std::array<double, 2>& to, double x)
        {
            if (from[1] < from[0])
                return lerp (to[1], to[0], normalise (from[1], from[0], x));
            return lerp (to[0], to[1], normalise (from[0], from[1], x));
        }

        struct TickSpec { double i1, i2, inc; };

        TickSpec tickSpec (double start, double stop, double count)
        {
            const double e10 = std::sqrt (50.0), e5 = std::sqrt (10.0), e2 = std::sqrt (2.0);
            const double step = (stop - start) / std::max (0.0, count);
            const double power = std::floor (std::log10 (step));
            const double error = step / std::pow (10.0, power);
            const double factor = error >= e10 ? 10 : error >= e5 ? 5 : error >= e2 ? 2 : 1;
            double i1, i2, inc;

            if (power < 0)
            {
                inc = std::pow (10.0, -power) / factor;
                i1 = jsRound (start * inc);
                i2 = jsRound (stop * inc);
                if (i1 / inc < start) ++i1;
                if (i2 / inc > stop) --i2;
                inc = -inc;
            }
            else
            {
                inc = std::pow (10.0, power) * factor;
                i1 = jsRound (start / inc);
                i2 = jsRound (stop / inc);
                if (i1 * inc < start) ++i1;
                if (i2 * inc > stop) --i2;
            }

            if (i2 < i1 && 0.5 <= count && count < 2)
                return tickSpec (start, stop, count * 2);
            return { i1, i2, inc };
        }

        /** The band layout d3 recomputes in rescale() (d3-scale.mjs:94-106). */
        struct BandLayout { double start, step, bandwidth; bool reverse; };

        BandLayout layoutOf (const BandScale& s)
        {
            const bool reverse = s.range[1] < s.range[0];
            double start = reverse ? s.range[1] : s.range[0];
            const double stop = reverse ? s.range[0] : s.range[1];
            const double inner = std::min (1.0, s.paddingInner);
            const double align = std::max (0.0, std::min (1.0, s.align));
            const double step = (stop - start) / std::max (1.0, s.count - inner + s.paddingOuter * 2);
            start += (stop - start - step * (s.count - inner)) * align;
            return { start, step, step * (1 - inner), reverse };
        }
    }

    double tickIncrement (double start, double stop, double count)  { return tickSpec (start, stop, count).inc; }

    std::vector<double> ticks (double start, double stop, double count)
    {
        if (! (count > 0))
            return {};
        if (scaleEq (start, stop))
            return { start };

        const bool reverse = stop < start;
        const auto spec = reverse ? tickSpec (stop, start, count) : tickSpec (start, stop, count);
        if (! (spec.i2 >= spec.i1))
            return {};

        const auto n = (size_t) (spec.i2 - spec.i1 + 1);
        std::vector<double> out (n);
        for (size_t i = 0; i < n; ++i)
        {
            const double k = (double) i;
            if (reverse)
                out[i] = spec.inc < 0 ? (spec.i2 - k) / -spec.inc : (spec.i2 - k) * spec.inc;
            else
                out[i] = spec.inc < 0 ? (spec.i1 + k) / -spec.inc : (spec.i1 + k) * spec.inc;
        }
        return out;
    }

    double LinearScale::operator() (double x) const  { return bimap (domain, range, x); }
    double LinearScale::invert (double y) const      { return bimap (range, domain, y); }

    std::vector<double> LinearScale::ticks (int count) const  { return charts::ticks (domain[0], domain[1], count); }

    LinearScale LinearScale::nice (int count) const
    {
        auto out = *this;
        double start = domain[0], stop = domain[1];
        size_t i0 = 0, i1 = 1;
        std::optional<double> prestep;

        if (stop < start)
        {
            std::swap (start, stop);
            std::swap (i0, i1);
        }

        for (int iter = 0; iter < 10; ++iter)
        {
            const double step = tickIncrement (start, stop, count);

            if (prestep.has_value() && scaleEq (step, *prestep))
            {
                out.domain[i0] = start;
                out.domain[i1] = stop;
                return out;
            }
            if (step > 0)
            {
                start = std::floor (start / step) * step;
                stop = std::ceil (stop / step) * step;
            }
            else if (step < 0)
            {
                start = std::ceil (start * step) / step;
                stop = std::floor (stop * step) / step;
            }
            else
            {
                break;
            }
            prestep = step;
        }
        return out;   // d3 returns the scale unchanged when the loop ends without converging
    }

    double BandScale::bandwidth() const  { return layoutOf (*this).bandwidth; }
    double BandScale::step() const       { return layoutOf (*this).step; }

    double BandScale::operator() (int index) const
    {
        if (index < 0 || index >= count)
            return qNaN;
        const auto l = layoutOf (*this);
        return l.start + l.step * (l.reverse ? count - 1 - index : index);
    }

    static BandScale asBand (const PointScale& p)
    {
        BandScale b;
        b.count = p.count;
        b.range = p.range;
        b.paddingInner = 1.0;
        b.paddingOuter = p.padding;
        b.align = p.align;
        return b;
    }

    double PointScale::step() const                  { return asBand (*this).step(); }
    double PointScale::operator() (int index) const  { return asBand (*this) (index); }
}
