#include "../FormTestHarness.h"
#include <openui_juce/components/markdown/MdFlow.h>
#include <algorithm>
#include <sys/types.h>
#include <stdlib.h>

// Milestone 5, Task 2.4 (MOO-950), Track 2 review M-9 and Ruling M12: the cost of streaming one long paragraph. Offscreen: no test
// here opens a window. MdFlow.h lays long text out in windows so a chunk costs the same at 6,000 characters as at 1,500.

using namespace openui;
using namespace openui::formtest;

namespace
{
    struct StreamTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }

        void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            lang::ToolResult r;
            r.ok = false;
            r.code = "tool-error";
            done (std::move (r));
        }
    };

    juce::String streamParagraph (int length)
    {
        juce::String s;

        while (s.length() < length)
            s << "word" << juce::String ((s.length() * 7) % 97) << (s.length() % 11 == 0 ? "longerwordhere " : " ");

        return s.substring (0, length);
    }

    /** Regular text with a bold run every few words, so the windows cut through more than one font. */
    juce::AttributedString mixedText (int length)
    {
        juce::AttributedString as;
        const auto regular = juce::Font (juce::FontOptions().withPointHeight (16.0f));
        const auto bold = regular.boldened();
        const auto text = streamParagraph (length);
        int at = 0;
        bool heavy = false;

        while (at < text.length())
        {
            const int next = std::min (text.length(), at + 37 + (at % 5) * 13);
            as.append (text.substring (at, next), heavy ? bold : regular, juce::Colours::black);
            heavy = ! heavy;
            at = next;
        }

        as.setWordWrap (juce::AttributedString::byWord);
        as.setLineSpacing (5.0f);
        return as;
    }

    struct TailCost
    {
        double worstMs = 0.0, medianMs = 0.0;
    };

    /** The paragraph is `length` characters at the end of the stream: everything before the last `tail` characters arrives in one
        push, then the last `tail` arrive one character at a time. Each chunk is timed through push and flush. */
    TailCost streamTail (const char* component, int length, int tail, bool& laidOut)
    {
        render::ComponentRegistry registry;
        render::registerStandardComponents (registry);
        StreamTools tools;
        render::Panel panel (registry, {}, tools);
        panel.setSize (420, 800);
        const auto paragraph = streamParagraph (length);
        panel.push (juce::String ("root = ") + component + "(\"" + paragraph.substring (0, length - tail));
        panel.flushForTesting();
        std::vector<double> times;

        for (int i = length - tail; i < length; ++i)
        {
            const auto start = juce::Time::getHighResolutionTicks();
            panel.push (paragraph.substring (i, i + 1));
            panel.flushForTesting();
            times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) * 1000.0);
        }

        panel.push ("\")\n");
        panel.end();
        panel.flushForTesting();
        auto* root = panel.reconciler().find ("root");
        laidOut = root != nullptr && root->getHeight() > 0;
        std::sort (times.begin(), times.end());
        return { times.back(), times[times.size() / 2] };
    }

    double loadAverage()
    {
        double load[3] = { 0, 0, 0 };
        getloadavg (load, 3);
        return load[0];
    }
}

struct MarkdownStreamingTests : juce::UnitTest
{
    MarkdownStreamingTests() : juce::UnitTest ("Markdown streaming", "render") {}

    void runTest() override
    {
        beginTest ("windowedLayoutEqualsOneShot: lines, ranges, origins, runs and size match a single createLayout");
        {
            for (const int length : { 1300, 2500, 6000 })
                for (const float width : { 240.0f, 420.0f, 16384.0f })
                {
                    const auto as = mixedText (length);
                    juce::TextLayout whole, windowed;
                    whole.createLayout (as, width);
                    const auto size = render::markdown::flowLayout (windowed, as, width);
                    const juce::String what = juce::String (length) + " chars at " + juce::String (width) + ": ";
                    expectEquals (windowed.getNumLines(), whole.getNumLines(), what + "line count");
                    expectWithinAbsoluteError (size.height, whole.getHeight(), 0.05f, what + "height");
                    expectWithinAbsoluteError (size.width, whole.getWidth(), 0.05f, what + "width");

                    for (int i = 0; i < std::min (windowed.getNumLines(), whole.getNumLines()); ++i)
                    {
                        const auto& a = windowed.getLine (i);
                        const auto& b = whole.getLine (i);
                        const auto where = what + "line " + juce::String (i) + " ";
                        expect (a.stringRange == b.stringRange, where + "character range");
                        expectWithinAbsoluteError (a.lineOrigin.y, b.lineOrigin.y, 0.05f, where + "baseline");
                        expectWithinAbsoluteError (a.lineOrigin.x, b.lineOrigin.x, 0.05f, where + "left edge");
                        expectEquals (a.runs.size(), b.runs.size(), where + "run count");

                        if (a.runs.size() == b.runs.size())
                            for (int r = 0; r < a.runs.size(); ++r)
                                expect (a.runs[r]->stringRange == b.runs[r]->stringRange && a.runs[r]->glyphs.size() == b.runs[r]->glyphs.size(),
                                        where + "run " + juce::String (r) + " range and glyphs");
                    }
                }
        }

        beginTest ("shortAndRightToLeftTextIsOnePiece: under the window threshold, or right to left, the layout is JUCE's own");
        {
            juce::AttributedString as;
            as.append (juce::String (juce::CharPointer_UTF8 ("\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d ")).paddedRight (' ', 2000), juce::Font (juce::FontOptions().withPointHeight (16.0f)), juce::Colours::black);
            as.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout whole, flowed;
            whole.createLayout (as, 300.0f);
            const auto size = render::markdown::flowLayout (flowed, as, 300.0f);
            expectEquals (flowed.getNumLines(), whole.getNumLines(), "right to left: same lines");
            expectWithinAbsoluteError (size.height, whole.getHeight(), 0.001f, "right to left: same height");
        }

        beginTest ("streamingCostIsFlat: a chunk costs about the same at 6,000 characters as at 1,500");
        {
            // Not a wall-clock bound (a loaded machine or a Debug build would flake it): the ratio of the median chunk at 6,000
            // characters to the median at 1,500. One layout of the whole paragraph grows about n^1.3, so without the windows the
            // ratio is about 6; with them it is about 1. The worst chunk is logged too, for the Ruling M12 numbers.
            for (const char* component : { "MarkDownRenderer", "TextContent" })
            {
                double median[3] = {}, worst[3] = {};
                int k = 0;

                for (const int length : { 1500, 3000, 6000 })
                {
                    bool laidOut = false;
                    const auto c = streamTail (component, length, 150, laidOut);
                    expect (laidOut, juce::String (component) + " " + juce::String (length) + ": the stream ends on a laid out paragraph");
                    median[k] = c.medianMs;
                    worst[k++] = c.worstMs;
                    logMessage (juce::String (component) + ": " + juce::String (length) + " chars, last 150 one at a time: median chunk "
                                + juce::String (c.medianMs, 2) + " ms, worst chunk " + juce::String (c.worstMs, 2) + " ms, load average "
                                + juce::String (loadAverage(), 2));
                }

                logMessage (juce::String (component) + ": median ratio 6000 over 1500 = " + juce::String (median[2] / median[0], 2)
                            + ", worst ratio = " + juce::String (worst[2] / worst[0], 2));
                expectLessThan (median[2], 3.0 * median[0], juce::String (component) + ": the median chunk at 6,000 is under 3x the median at 1,500");
            }
        }
    }
};

static MarkdownStreamingTests markdownStreamingTests;
