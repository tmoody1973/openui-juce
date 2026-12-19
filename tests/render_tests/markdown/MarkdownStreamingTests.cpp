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


    /** Text whose fonts differ across likely window cuts. kind 0: inline mono code (14/16 of the body, so a smaller ascent) in
        every sixty characters; 1: an emoji in the body font; 2: CJK; 3: a hard newline every `period` characters (period near the
        window size, so a newline lands on a cut). */
    juce::AttributedString seamText (int length, int kind, int period = 0)
    {
        juce::AttributedString as;
        const auto body = juce::Font (juce::FontOptions().withPointHeight (16.0f));
        const auto mono = juce::Font (juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName()).withPointHeight (14.0f));
        const auto text = streamParagraph (length);
        const char* special[] = { nullptr, "\xf0\x9f\x98\x80", "\xe4\xb8\xad\xe6\x96\x87\xe5\xad\x97", nullptr };
        int at = 0, n = 0;

        while (at < text.length())
        {
            const int next = std::min (text.length(), at + 23 + (n % 4) * 7);
            auto piece = text.substring (at, next);

            if (kind == 3)
            {
                for (int i = at; i < next; ++i)
                    if (period > 0 && i % period == period - 1)
                        piece = piece.replaceSection (i - at, 1, "\n");
            }

            if (kind == 0 && n % 2 == 1)
                as.append (piece, mono, juce::Colours::black);
            else
                as.append (piece, body, juce::Colours::black);

            if (special[kind] != nullptr && n % 3 == 2)
                as.append (juce::String (juce::CharPointer_UTF8 (special[kind])), body, juce::Colours::black);

            at = next;
            ++n;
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
       #if ! JUCE_WINDOWS
        getloadavg (load, 3);   // POSIX only; on Windows the load is unknown and logged as 0 (not loaded)
       #endif
        return load[0];
    }
}

struct MarkdownStreamingTests : juce::UnitTest
{
    MarkdownStreamingTests() : juce::UnitTest ("Markdown streaming", "render") {}

    void compareToOneShot (const juce::AttributedString& as, float width, const juce::String& what)
    {
        using namespace render::markdown;
        flowimpl::cache().clear();
        juce::TextLayout whole, windowed;
        whole.createLayout (as, width);
        const auto size = flowLayout (windowed, as, width);
        expect (! flowimpl::cache().empty(), what + "the windowed path was taken");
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
            expectWithinAbsoluteError (a.ascent, b.ascent, 0.05f, where + "ascent");
            expectEquals (a.runs.size(), b.runs.size(), where + "run count");

            if (a.runs.size() == b.runs.size())
                for (int r = 0; r < a.runs.size(); ++r)
                    expect (a.runs[r]->stringRange == b.runs[r]->stringRange && a.runs[r]->glyphs.size() == b.runs[r]->glyphs.size(),
                            where + "run " + juce::String (r) + " range and glyphs");
        }
    }

    void runTest() override
    {
        beginTest ("windowedLayoutEqualsOneShot: lines, ranges, origins, runs and size match a single createLayout");
        {
            // Widths below the window size, so the windowed path is the one taken (checked: the window cache fills). The old 16384
            // width gave one line a window and always fell back to the one-shot path, so it tested nothing.
            for (const int length : { 1300, 2500, 6000 })
                for (const float width : { 200.0f, 240.0f, 420.0f, 900.0f })
                    compareToOneShot (mixedText (length), width, juce::String (length) + " chars at " + juce::String (width) + ": ");
        }

        beginTest ("windowedLayoutEqualsOneShotAcrossSeams: mono code, emoji, CJK and hard newlines around window cuts (N-1, N-2)");
        {
            // The first cut falls near character 800 and the next ones follow the line starts, so spans every 23 to 44 characters and
            // newlines every 799, 800, 801 and 797 characters straddle them at many widths.
            for (const float width : { 200.0f, 240.0f, 300.0f, 420.0f, 640.0f })
            {
                for (const int kind : { 0, 1, 2 })
                    compareToOneShot (seamText (2600, kind), width,
                                      juce::String (kind == 0 ? "mono" : kind == 1 ? "emoji" : "CJK") + " at " + juce::String (width) + ": ");

                for (const int period : { 797, 799, 800, 801 })
                    compareToOneShot (seamText (2600, 3, period), width, "newline every " + juce::String (period) + " at " + juce::String (width) + ": ");
            }
        }

        beginTest ("rightToLeftScriptsAreDetected: every right to left block and control falls back to one layout (N-3)");
        {
            using render::markdown::flowimpl::hasRightToLeft;
            const juce::juce_wchar rtl[] = { 0x05D0, 0x0627, 0x061C, 0x0710, 0x07C0, 0x0800, 0x08A0, 0x200F, 0x202B, 0x202E, 0x2067, 0xFB1D, 0xFB50,
                                       0xFDF0, 0xFE70, 0xFEFC, 0x10800, 0x10B00, 0x10D00, 0x10FFF, 0x1E800, 0x1EE00, 0x1EFFF };

            for (const auto c : rtl)
                expect (hasRightToLeft (juce::String::charToString (c) + " text"), "U+" + juce::String::toHexString ((int) c).toUpperCase() + " is right to left");

            const juce::juce_wchar ltr[] = { 'a', 0x00E9, 0x0416, 0x4E2D, 0x200E, 0x202A, 0x2066, 0xFB00, 0xFE0F, 0xFF21, 0x1F600, 0x1D400 };

            for (const auto c : ltr)
                expect (! hasRightToLeft (juce::String::charToString (c) + " text"), "U+" + juce::String::toHexString ((int) c).toUpperCase() + " is not");
        }

        beginTest ("cacheKeyCarriesFullFontIdentity: fonts that differ only in metrics, scale, kerning or underline miss (N-4)");
        {
            using render::markdown::flowimpl::keyOf;
            const auto key = [] (const juce::Font& f)
            {
                juce::AttributedString as;
                as.append ("some text to lay out", f, juce::Colours::black);
                return keyOf (as, 300.0f);
            };

            const juce::Font base (juce::FontOptions().withPointHeight (16.0f));
            const auto k = key (base);
            expect (k == key (juce::Font (juce::FontOptions().withPointHeight (16.0f))), "the same font gives the same key");
            expect (k != key (juce::Font (juce::FontOptions().withPointHeight (16.0f).withMetricsKind (juce::TypefaceMetricsKind::legacy))), "metrics kind");
            expect (k != key (base.withHorizontalScale (1.2f)), "horizontal scale");
            expect (k != key (base.withExtraKerningFactor (0.1f)), "extra kerning");
            expect (k != key (juce::Font (juce::FontOptions().withPointHeight (16.0f).withUnderline())), "underline");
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
