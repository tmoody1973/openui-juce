#include <cmath>
#include <algorithm>
#include <map>
#include <utility>
#include <vector>
#include <openui_juce/openui_juce.h>
#include <openui_juce/components/charts/Scales.h>
#include <openui_juce/components/charts/Shapes.h>

using namespace openui::render::charts;

// Milestone 5, Track 1, task 1.1: the d3 scale and shape ports against vectors that tools/chart-vectors/make-vectors.mjs
// generated from d3-scale 4.0.3 / d3-shape 3.2.1 / d3-array 3.2.5. Numbers within 1e-9; paths compared as SVG parsed by
// juce::Drawable::parseSVGPath (juce_Drawable.h:199) and sampled in double precision at 64 fractions of their own length within 0.01 px (see Walk for why not getPointAlongPath).

namespace
{
    constexpr double numTol = 1e-9;
    constexpr float pathTol = 0.01f;

    /** The generator writes non-finite numbers as strings. */
    double num (const juce::var& v)
    {
        if (v.isString())
        {
            const auto s = v.toString();
            return s == "NaN" ? std::nan ("") : s == "Infinity" ? HUGE_VAL : -HUGE_VAL;
        }
        return (double) v;
    }

    std::vector<double> nums (const juce::var& v)
    {
        std::vector<double> out;
        if (auto* a = v.getArray())
            for (auto& e : *a)
                out.push_back (num (e));
        return out;
    }

    bool same (double got, double want)
    {
        if (std::isnan (want))  return std::isnan (got);
        if (std::isinf (want))  return std::isinf (got) && std::signbit (got) == std::signbit (want);
        return std::abs (got - want) <= numTol * std::max (1.0, std::abs (want));
    }

    juce::var loadVectors()
    {
        return juce::JSON::parse (juce::File (__FILE__).getSiblingFile ("d3-vectors.json"));
    }

    std::vector<juce::Point<double>> points (const juce::var& v)
    {
        std::vector<juce::Point<double>> out;
        for (auto& p : *v.getArray())
            out.push_back (p.isVoid() ? nullPoint() : juce::Point<double> (num (p[0]), num (p[1])));
        return out;
    }
}

struct ChartScaleShapeTests : juce::UnitTest
{
    ChartScaleShapeTests() : juce::UnitTest ("Chart scales", "render") {}

    void expectNums (const std::vector<double>& got, const std::vector<double>& want, const juce::String& what)
    {
        bool ok = got.size() == want.size();
        for (size_t i = 0; ok && i < got.size(); ++i)
            ok = same (got[i], want[i]);
        expect (ok, what + " (got " + juce::String ((int) got.size()) + " values, want " + juce::String ((int) want.size()) + ")");
    }

    /** A path as segments in double precision, sampled at a fraction of its own length (the plan's method). JUCE's own
        getLength / getPointAlongPath add float segment lengths into a float total, which drifts by up to 0.2 px on a dense
        polyline of a full circle at r = 150, so the comparison cannot use them. Curves are flattened in 512 steps (under
        0.0002 px at r = 150); closePath adds the closing segment; no segment joins one subpath to the next, as in JUCE. */
    struct Walk
    {
        using P = juce::Point<double>;
        std::vector<std::pair<P, P>> segments;
        std::vector<double> ends;   // distance at the end of each segment
        double total = 0.0;

        explicit Walk (const juce::Path& path)
        {
            juce::Path::Iterator it (path);
            P cur, first;
            auto add = [&] (P to) { total += cur.getDistanceFrom (to); segments.push_back ({ cur, to }); ends.push_back (total); cur = to; };
            while (it.next())
            {
                switch (it.elementType)
                {
                    case juce::Path::Iterator::startNewSubPath: cur = first = { it.x1, it.y1 }; break;
                    case juce::Path::Iterator::lineTo:          add ({ it.x1, it.y1 }); break;
                    case juce::Path::Iterator::closePath:       add (first); break;
                    case juce::Path::Iterator::quadraticTo:
                    {
                        const P a = cur, b { it.x1, it.y1 }, c { it.x2, it.y2 };
                        for (int i = 1; i <= flattenSteps; ++i)
                        {
                            const double t = (double) i / flattenSteps, u = 1 - t;
                            add ({ u * u * a.x + 2 * u * t * b.x + t * t * c.x, u * u * a.y + 2 * u * t * b.y + t * t * c.y });
                        }
                        break;
                    }
                    case juce::Path::Iterator::cubicTo:
                    {
                        const P a = cur, b { it.x1, it.y1 }, c { it.x2, it.y2 }, d { it.x3, it.y3 };
                        for (int i = 1; i <= flattenSteps; ++i)
                        {
                            const double t = (double) i / flattenSteps, u = 1 - t;
                            const double w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
                            add ({ w0 * a.x + w1 * b.x + w2 * c.x + w3 * d.x, w0 * a.y + w1 * b.y + w2 * c.y + w3 * d.y });
                        }
                        break;
                    }
                }
            }
        }

        P at (double fraction) const
        {
            if (segments.empty())
                return {};
            if (total <= 0.0)
                return segments.front().first;
            const double d = fraction * total;
            const auto i = std::min ((size_t) (std::upper_bound (ends.begin(), ends.end(), d) - ends.begin()), segments.size() - 1);
            const double s0 = i == 0 ? 0.0 : ends[i - 1], len = ends[i] - s0;
            const double t = len > 0.0 ? (d - s0) / len : 0.0;
            const auto& [a, b] = segments[i];
            return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
        }

        static constexpr int flattenSteps = 512;
    };

    /** What one comparison measured; `problem` is empty when the two paths agree. */
    struct PathCheck
    {
        float worst = 0.0f;        // largest distance between the paths sampled at 64 equal fractions of their own length
        float worstStart = 0.0f;   // largest distance between matching subpath start points
        juce::String problem;
    };

    static std::vector<juce::Point<float>> subpathStarts (const juce::Path& p)
    {
        std::vector<juce::Point<float>> out;
        juce::Path::Iterator it (p);   // juce_Path.h:732
        while (it.next())
            if (it.elementType == juce::Path::Iterator::startNewSubPath)
                out.push_back ({ it.x1, it.y1 });
        return out;
    }

    /** Samples both paths at 64 fractions of their own length and also compares every subpath start point. The start
        points matter for lone points: d3 draws them as "M x,y Z", which JUCE treats as an empty path, so sampling alone
        cannot see where (or whether) the dot was placed. */
    static PathCheck comparePaths (const juce::Path& got, const juce::Path& want)
    {
        PathCheck c;
        if (got.isEmpty() != want.isEmpty())
            c.problem << "emptiness differs; ";

        const auto gs = subpathStarts (got), ws = subpathStarts (want);
        if (gs.size() != ws.size())
            c.problem << "subpath count " << (int) gs.size() << " vs " << (int) ws.size() << "; ";
        else
            for (size_t i = 0; i < gs.size(); ++i)
                c.worstStart = std::max (c.worstStart, gs[i].getDistanceFrom (ws[i]));
        if (c.worstStart > pathTol)
            c.problem << "subpath start off by " << c.worstStart << " px; ";

        const Walk wg (got), ww (want);
        for (int k = 0; k < 64; ++k)
        {
            const double f = ((double) k + 0.5) / 64.0;   // mid-bin: k / 63 lands exactly on subpath joins (donut: 2/3) where either side is a valid answer
            c.worst = std::max (c.worst, (float) wg.at (f).getDistanceFrom (ww.at (f)));
        }
        if (c.worst > pathTol)
            c.problem << "worst sample distance " << c.worst << " px; ";
        return c;
    }

    /** Asserts agreement and records the measured worst distance under `group`, so the margin is visible in the output. */
    void expectSamePath (const juce::Path& got, const juce::Path& want, const juce::String& what, const juce::String& group, bool assertIt = true)
    {
        const auto c = comparePaths (got, want);
        auto& g = worst[group];
        g = std::max (g, c.worst);
        if (assertIt)
            expect (c.problem.isEmpty(), what + ": " + c.problem);
    }

    void expectSamePath (const juce::Path& got, const juce::String& svg, const juce::String& what, const juce::String& group)
    {
        expectSamePath (got, juce::Drawable::parseSVGPath (svg), what + " for " + svg, group);
    }

    void reportWorst()
    {
        for (auto& [group, w] : worst)
            logMessage ("worst path distance, " + group + ": " + juce::String (w, 5) + " px (tolerance " + juce::String (pathTol) + ")");
        worst.clear();
    }

    /** Rebuilds a path from the drawing calls d3's arc made on a recording context (moveTo, lineTo, arc, closePath), expanding
        each arc with exact trigonometry in steps of 0.001 rad. Semantics follow d3-path's arc(): a line to the arc's start unless
        the pen is already there, da normalised into [0, tau), a full circle when da exceeds tau - epsilon. parseSVGPath cannot be
        the reference at chart radii: it turns arcs into cubics that drift by about 0.04 px at r = 150. */
    static juce::Path pathFromOps (const juce::var& ops)
    {
        constexpr double eps = 1e-6, tau = 6.283185307179586, tauEps = tau - eps, step = 0.001;
        juce::Path p;
        bool pen = false;
        double cx = 0, cy = 0;
        auto move = [&] (double x, double y) { p.startNewSubPath ((float) x, (float) y); cx = x; cy = y; pen = true; };
        auto line = [&] (double x, double y) { p.lineTo ((float) x, (float) y); cx = x; cy = y; };

        for (auto& op : *ops.getArray())
        {
            const auto kind = op[0].toString();
            if (kind == "M")      move (num (op[1]), num (op[2]));
            else if (kind == "L") line (num (op[1]), num (op[2]));
            else if (kind == "Z") p.closeSubPath();
            else if (kind == "A")
            {
                const double x = num (op[1]), y = num (op[2]), r = num (op[3]), a0 = num (op[4]), a1 = num (op[5]);
                const bool ccw = (int) op[6] != 0;
                const double x0 = x + r * std::cos (a0), y0 = y + r * std::sin (a0);
                if (! pen)
                    move (x0, y0);
                else if (std::abs (cx - x0) > eps || std::abs (cy - y0) > eps)
                    line (x0, y0);
                if (r == 0.0)
                    continue;
                double da = ccw ? a0 - a1 : a1 - a0;
                if (da < 0)
                    da = std::fmod (da, tau) + tau;
                const double sweep = da > tauEps ? tau : da;
                if (! (da > eps))
                    continue;
                const double sign = ccw ? -1.0 : 1.0;
                const int n = (int) std::ceil (sweep / step);
                for (int k = 1; k <= n; ++k)
                {
                    const double ang = a0 + sign * sweep * k / n;
                    line (x + r * std::cos (ang), y + r * std::sin (ang));
                }
            }
        }
        return p;
    }

    std::map<juce::String, float> worst;

    void runTest() override
    {
        beginTest ("Chart scales: d3 vectors load");
        const auto v = loadVectors();
        expect (v.isObject(), "d3-vectors.json parses");

        beginTest ("Chart scales: linear values, invert, ticks and nice match d3");
        for (auto& c : *v["linear"].getArray())
        {
            LinearScale s;
            s.domain = { num (c["domain"][0]), num (c["domain"][1]) };
            s.range = { num (c["range"][0]), num (c["range"][1]) };
            const auto xs = nums (c["xs"]);
            std::vector<double> got, inv;
            for (auto x : xs) { got.push_back (s (x)); inv.push_back (s.invert (x)); }
            const juce::String id = juce::JSON::toString (c["domain"], true) + " -> " + juce::JSON::toString (c["range"], true);
            expectNums (got, nums (c["values"]), "values " + id);
            expectNums (inv, nums (c["inverts"]), "invert " + id);

            for (int n = 1; n <= 12; ++n)
                expectNums (s.ticks (n), nums (c["ticks"][juce::Identifier (juce::String (n))]), "ticks(" + juce::String (n) + ") " + id);

            if (auto* nice = c["nice"].getDynamicObject())
                for (auto& prop : nice->getProperties())
                {
                    const auto nz = s.nice (prop.name.toString().getIntValue());
                    expectNums ({ nz.domain[0], nz.domain[1] }, nums (prop.value["domain"]), "nice(" + prop.name.toString() + ") domain " + id);
                    expectNums (nz.ticks (prop.name.toString().getIntValue()), nums (prop.value["ticks"]), "nice ticks " + id);
                    std::vector<double> nv;
                    for (auto x : xs) nv.push_back (nz (x));
                    expectNums (nv, nums (prop.value["values"]), "nice values " + id);
                }
        }
        for (auto& t : *v["rawTicks"].getArray())
            expectNums (ticks (num (t["start"]), num (t["stop"]), num (t["count"])), nums (t["ticks"]), "d3-array ticks " + juce::JSON::toString (t, true));

        beginTest ("Chart scales: band and point scales match d3");
        for (auto& c : *v["band"].getArray())
        {
            BandScale s;
            s.count = (int) c["n"];
            s.range = { num (c["range"][0]), num (c["range"][1]) };
            s.paddingInner = num (c["paddingInner"]);
            s.paddingOuter = num (c["paddingOuter"]);
            s.align = num (c["align"]);
            std::vector<double> got;
            for (int i = 0; i < s.count; ++i) got.push_back (s (i));
            const juce::String id = "band n=" + c["n"].toString() + " " + juce::JSON::toString (c, true).substring (0, 90);
            expectNums (got, nums (c["values"]), id);
            expect (same (s.bandwidth(), num (c["bandwidth"])), "bandwidth " + id);
            expect (same (s.step(), num (c["step"])), "step " + id);
            expect (std::isnan (s (s.count)) && std::isnan (s (-1)), "out-of-domain index is NaN");
        }
        for (auto& c : *v["point"].getArray())
        {
            PointScale s;
            s.count = (int) c["n"];
            s.range = { num (c["range"][0]), num (c["range"][1]) };
            s.padding = num (c["padding"]);
            s.align = num (c["align"]);
            std::vector<double> got;
            for (int i = 0; i < s.count; ++i) got.push_back (s (i));
            expectNums (got, nums (c["values"]), "point n=" + c["n"].toString() + " padding " + c["padding"].toString());
            expect (same (s.step(), num (c["step"])), "point step");
        }

        beginTest ("Chart scales: line paths for linear, monotoneX and step match d3 (null point breaks the line)");
        for (auto& c : *v["lines"].getArray())
        {
            const auto name = c["curve"].toString();
            const auto curve = name == "linear" ? Curve::linear : name == "monotoneX" ? Curve::monotoneX : Curve::step;
            expectSamePath (linePath (points (c["points"]), curve), c["svg"].toString(), name + "/" + c["name"].toString(), "line " + name);
        }
        reportWorst();

        beginTest ("Chart scales: arcs with pad angle and corner radius match d3");
        for (auto& c : *v["arcs"].getArray())
        {
            ArcSpec a;
            a.innerRadius = num (c["innerRadius"]);  a.outerRadius = num (c["outerRadius"]);
            a.startAngle = num (c["startAngle"]);    a.endAngle = num (c["endAngle"]);
            a.padAngle = num (c["padAngle"]);        a.cornerRadius = num (c["cornerRadius"]);
            const auto got = arcPath (a);
            const auto exact = pathFromOps (c["ops"]);
            const bool chart = a.outerRadius > 60.0 || a.innerRadius > 60.0;
            const auto name = "arc " + c["name"].toString();
            expectSamePath (got, exact, name + " (exact reference)", chart ? "arc r>=100 vs exact d3 calls" : "arc r<=30 vs exact d3 calls");
            if (chart)   // diagnostic only: shows how far parseSVGPath's cubic arcs drift from d3 at chart radii (not asserted)
                expectSamePath (got, juce::Drawable::parseSVGPath (c["svg"].toString()), name, "arc r>=100 vs parseSVGPath (not asserted)", false);
            else         // at small radii parseSVGPath is accurate enough, which also cross-checks pathFromOps itself
            {
                expectSamePath (got, c["svg"].toString(), name, "arc r<=30 vs parseSVGPath");
                expectSamePath (exact, juce::Drawable::parseSVGPath (c["svg"].toString()), name + " (exact reference vs parseSVGPath)", "reference r<=30 vs parseSVGPath");
            }
        }
        reportWorst();

        beginTest ("Chart scales: the path comparison catches a displaced lone point and a wrong arc");
        {
            juce::Path lone, shifted;
            lone.startNewSubPath (30.0f, 5.0f);      lone.closeSubPath();
            shifted.startNewSubPath (30.5f, 5.0f);   shifted.closeSubPath();
            expect (comparePaths (lone, lone).problem.isEmpty(), "identical lone points agree");
            expect (comparePaths (lone, shifted).problem.isNotEmpty(), "a lone point 0.5 px off must be reported (both paths are 'empty' to JUCE)");
            juce::Path none;
            expect (comparePaths (lone, none).problem.isNotEmpty(), "a dropped lone point must be reported");

            ArcSpec a;  a.innerRadius = 100;  a.outerRadius = 150;  a.startAngle = 0;  a.endAngle = 2.0;
            ArcSpec b = a;  b.outerRadius = 150.05;
            expect (comparePaths (arcPath (a), arcPath (a)).problem.isEmpty(), "identical arcs agree");
            expect (comparePaths (arcPath (a), arcPath (b)).problem.isNotEmpty(), "an arc 0.05 px too large must be reported");
        }

        beginTest ("Chart scales: pie layout matches d3 (descending, 12 o'clock, all-zero)");
        for (auto& c : *v["pies"].getArray())
        {
            PieOptions o;
            o.startAngle = num (c["startAngle"]);  o.endAngle = num (c["endAngle"]);  o.padAngle = num (c["padAngle"]);
            const auto got = pieLayout (nums (c["values"]), o);
            const auto& want = *c["arcs"].getArray();
            expect (got.size() == (size_t) want.size(), "pie " + c["name"].toString() + " slice count");
            for (size_t i = 0; i < got.size() && i < (size_t) want.size(); ++i)
                expect (same (got[i].startAngle, num (want[(int) i]["startAngle"])) && same (got[i].endAngle, num (want[(int) i]["endAngle"]))
                            && same (got[i].padAngle, num (want[(int) i]["padAngle"])),
                        "pie " + c["name"].toString() + " slice " + juce::String ((int) i));
        }
    }
};

static ChartScaleShapeTests chartScaleShapeTests;
