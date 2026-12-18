#include "ChartTestSupport.h"
#include <openui_juce/components/charts/Scatter.h>
#include "../FormTestHarness.h"
#include "../SnapshotCompare.h"
#include "GalleryCatalog.h"

// Chart streaming and stress tests (task 1.6, MOO-949), over every chart sample in apps/gallery/samples. Review focus 1: a chart
// whose data arrives one value at a time keeps one instance and ends where a one-shot parse does. Review focus 5: very long
// labels and huge values at 320 px stay inside the component. Offscreen only: no window is shown.
namespace
{
    ChartFrame* csFindChart (juce::Component& c)
    {
        if (auto* f = dynamic_cast<ChartFrame*> (&c))
            return f;

        for (auto* child : c.getChildren())
            if (auto* found = csFindChart (*child))
                return found;

        return nullptr;
    }

    int csCountCharts (juce::Component& c)
    {
        int n = dynamic_cast<ChartFrame*> (&c) != nullptr ? 1 : 0;

        for (auto* child : c.getChildren())
            n += csCountCharts (*child);

        return n;
    }

    juce::String csDescribe (const std::vector<openui::lang::Diagnostic>& all)
    {
        juce::String out;

        for (const auto& d : all)
            out << " [" << d.code << " " << d.statementId << " " << d.component << ": " << d.message << "]";

        return out;
    }

    juce::String csLong (const juce::String& stem)  { return stem + juce::String::repeatedString ("w", 200 - stem.length()); }
}

class ChartStreamingTests final : public juce::UnitTest
{
public:
    ChartStreamingTests() : juce::UnitTest ("Chart streaming", "render") {}

    void runTest() override
    {
        everyChartStreamsOneValueAtATime();
        longLabelsAt320();
    }

private:
    void everyChartStreamsOneValueAtATime()
    {
        beginTest ("everyChartStreamsOneValueAtATime: each chart sample, one character per push: one instance from the first mount, no diagnostics, the one-shot picture at the end");
        int charts = 0;

        for (const auto& sample : gallery::componentSamples())
        {
            if (! sample.title.endsWith ("Chart") || sample.chunks.empty())
                continue;

            ++charts;
            const auto& program = sample.chunks.front();
            formtest::FmHarness streamed, oneShot;
            streamed.panel.setSize (480, 1200);
            streamed.panel.setVisible (true);
            juce::Component::SafePointer<ChartFrame> first;   // a freed chart whose address is reused cannot pass for the old one
            bool lost = false, several = false, seen = false;

            for (int i = 0; i < program.length(); ++i)
            {
                streamed.panel.push (program.substring (i, i + 1));
                streamed.panel.flushForTesting();
                auto* now = csFindChart (streamed.panel);
                several = several || csCountCharts (streamed.panel) > 1;

                if (! seen)
                {
                    first = now;
                    seen = now != nullptr;
                }
                else if (first == nullptr || now != first.getComponent())
                    lost = true;
            }

            streamed.panel.end();
            streamed.panel.flushForTesting();
            expect (first != nullptr, sample.title + ": a chart was mounted and is still alive");
            expect (! lost, sample.title + ": the chart instance changed or went away while streaming");
            expect (! several, sample.title + ": more than one chart was mounted at once");
            expect (csFindChart (streamed.panel) == first.getComponent(), sample.title + ": the same instance at the end");
            const auto diagnostics = streamed.panel.diagnostics();
            expectEquals ((int) diagnostics.size(), 0, sample.title + ": no diagnostics" + csDescribe (diagnostics));

            oneShot.panel.setSize (480, 1200);
            oneShot.panel.setVisible (true);
            oneShot.panel.push (program);
            oneShot.panel.end();
            oneShot.panel.flushForTesting();

            const auto a = openui::tests::renderAt (streamed.panel, 480), b = openui::tests::renderAt (oneShot.panel, 480);
            const auto d = openui::tests::diffImages (a, b);
            expect (openui::tests::imagesMatch (d), sample.title + ": streamed picture differs from the one-shot picture in " + juce::String (d.differing) + " of "
                                                    + juce::String (d.total) + " pixels" + (d.sizeMismatch ? " (sizes differ)" : ""));
        }

        expect (charts >= 9, "the sweep found the chart samples: " + juce::String (charts));
    }

    //==================================================================================================================
    struct Case { juce::String name, program; };

    static std::vector<Case> longCases (bool longLabels)
    {
        const auto label = [longLabels] (const juce::String& stem) { return "\"" + (longLabels ? csLong (stem) : stem) + "\""; };
        const juce::String big = "1000000000000000";
        const auto labels = "[" + label ("alpha") + ", " + label ("beta") + ", " + label ("gamma") + "]";
        const auto series = "[Series(" + label ("first") + ", [" + big + ", 2000000000000000, 3000000000000000]), Series(" + label ("second") + ", [" + big + ", 500, 7])]";
        std::vector<Case> out;

        for (const juce::String kind : { "BarChart", "HorizontalBarChart", "LineChart", "AreaChart" })
        {
            const auto variant = kind.contains ("Bar") ? "grouped" : "natural";   // each chart's own variant names
            out.push_back ({ kind, "root = " + kind + "(" + labels + ", " + series + ", \"" + variant + "\", " + label ("x") + ", " + label ("y") + ")\n" });
        }

        out.push_back ({ "RadarChart", "root = RadarChart(" + labels + ", " + series + ")\n" });
        const auto values = "[" + big + ", 2000000000000000, 5]";

        for (const juce::String kind : { "PieChart", "RadialChart", "SingleStackedBarChart" })
            out.push_back ({ kind, "root = " + kind + "(" + labels + ", " + values + ")\n" });

        out.push_back ({ "ScatterChart", "root = ScatterChart([ScatterSeries(" + label ("one") + ", [Point(" + big + ", " + big + "), Point(5, 6)]), ScatterSeries(" + label ("two")
                                          + ", [Point(2000000000000000, 1)])], " + label ("x") + ", " + label ("y") + ")\n" });
        return out;
    }

    struct Timed
    {
        double ms = 0.0;
        bool mounted = false;
    };

    /** Builds `c` at 320 px, checks everything stays inside the bounds, paints once; returns the time that took. */
    Timed buildAt320 (const Case& c, bool check)
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();
        formtest::FmHarness h;
        h.panel.setSize (320, 1200);
        h.panel.setVisible (true);
        h.panel.push (c.program);
        h.panel.end();
        h.panel.flushForTesting();
        auto* chart = csFindChart (h.panel);

        if (check)
            expect (chart != nullptr, c.name + ": mounted");

        if (chart == nullptr)
            return {};

        chart->setSize (320, chart->getPreferredHeight (320));
        const auto bounds = chart->getLocalBounds();
        const auto scatter = dynamic_cast<ScatterChart*> (chart);
        const auto plot = scatter != nullptr ? scatter->geometry().plot : chart->plotBounds();   // Scatter lays out its own axes

        if (check)
        {
            expect (plot.getWidth() >= 0.0f && plot.getHeight() >= 0.0f, c.name + ": the plot has no negative size");
            expect (bounds.toFloat().expanded (0.01f).contains (plot), c.name + ": the plot rectangle is inside the chart: " + plot.toString());

            for (auto* child : chart->getChildren())
            {
                expect (child->getWidth() >= 0 && child->getHeight() >= 0, c.name + ": a child has no negative size");
                expect (bounds.contains (child->getBounds()), c.name + ": a child is inside the chart: " + child->getBounds().toString());
            }

            expect (chart->getHeight() > 0, c.name + ": the chart has a height");
        }

        const auto img = ccPaint (*chart);   // painting must not throw or stall either
        const auto ms = juce::Time::getMillisecondCounterHiRes() - start;

        if (check)
        {
            expect (img.isValid());
            const auto diagnostics = h.panel.diagnostics();
            expectEquals ((int) diagnostics.size(), 0, c.name + ": no diagnostics" + csDescribe (diagnostics));
        }

        return { ms, true };
    }

    void longLabelsAt320()
    {
        beginTest ("longLabelsAt320: 200 character labels and values of 1e15 at width 320: everything inside the bounds, no negative size, and no slower than the same chart with short labels by more than a fixed factor");
        const auto shortCases = longCases (false);
        const auto longOnes = longCases (true);

        for (size_t i = 0; i < longOnes.size(); ++i)
        {
            buildAt320 (shortCases[i], false);   // warm the font and glyph caches so neither side pays for them
            Timed shortTime { 1.0e12, true }, longTime { 1.0e12, true };

            for (int run = 0; run < 3; ++run)   // the fastest of three on each side, so one load spike cannot decide it
            {
                shortTime.ms = std::min (shortTime.ms, buildAt320 (shortCases[i], false).ms);
                longTime.ms = std::min (longTime.ms, buildAt320 (longOnes[i], run == 0).ms);
            }

            // A ratio, not wall-clock, so machine load cancels. The linear word cut this guards against took about 300 times as long;
            // 10 times and 50 ms leave room for the real extra work of long text and fail a quadratic regression. The legend and layout
            // counters in "Chart paint cost" cover the other quadratic cases without a clock.
            expect (longTime.ms <= 10.0 * shortTime.ms + 50.0, longOnes[i].name + ": long labels took " + juce::String (longTime.ms, 0) + " ms against "
                                                              + juce::String (shortTime.ms, 0) + " ms with short labels");
        }
    }
};

static ChartStreamingTests chartStreamingTests;
