#include <cmath>
#include <openui_juce/openui_juce.h>
#include <openui_juce/components/charts/Scales.h>
#include <openui_juce/components/charts/Shapes.h>

using namespace openui::render::charts;

// Milestone 5, Track 1, task 1.1: the d3 scale and shape ports against vectors that tools/chart-vectors/make-vectors.mjs
// generated from d3-scale 4.0.3 / d3-shape 3.2.1 / d3-array 3.2.5. Numbers within 1e-9; paths compared as SVG parsed by
// juce::Drawable::parseSVGPath (juce_Drawable.h:199) and sampled with Path::getPointAlongPath (juce_Path.h:183) at 64 fractions within 0.01 px.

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
        if (std::isinf (want))  return got == want;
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

    /** Both paths sampled at 64 fractions of their own length. */
    void expectSamePath (const juce::Path& got, const juce::String& svg, const juce::String& what)
    {
        const auto want = juce::Drawable::parseSVGPath (svg);
        expect (got.isEmpty() == want.isEmpty(), what + ": emptiness differs for " + svg);
        const auto lg = got.getLength ({}, 0.001f), lw = want.getLength ({}, 0.001f);
        float worst = 0.0f;
        for (int k = 0; k < 64; ++k)
        {
            const float f = ((float) k + 0.5f) / 64.0f;   // mid-bin: k / 63 lands exactly on subpath joins (donut: 2/3) where either side is a valid answer
            worst = std::max (worst, got.getPointAlongPath (lg * f, {}, 0.001f).getDistanceFrom (want.getPointAlongPath (lw * f, {}, 0.001f)));
        }
        expect (worst <= pathTol, what + ": worst sample distance " + juce::String (worst) + " px for " + svg);
    }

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
            expectSamePath (linePath (points (c["points"]), curve), c["svg"].toString(), name + "/" + c["name"].toString());
        }

        beginTest ("Chart scales: arcs with pad angle and corner radius match d3");
        for (auto& c : *v["arcs"].getArray())
        {
            ArcSpec a;
            a.innerRadius = num (c["innerRadius"]);  a.outerRadius = num (c["outerRadius"]);
            a.startAngle = num (c["startAngle"]);    a.endAngle = num (c["endAngle"]);
            a.padAngle = num (c["padAngle"]);        a.cornerRadius = num (c["cornerRadius"]);
            expectSamePath (arcPath (a), c["svg"].toString(), "arc " + c["name"].toString());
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
