#include "../FormTestHarness.h"
#include <openui_juce/components/cards/Metrics.h>
#include <cmath>
#include <set>
#include <limits>

using namespace openui;
using namespace openui::formtest;
using openui::render::cards::MetricTone;
using openui::render::cards::MetricView;

// MetricIndicatorInline and MetricIndicatorWithStrikethrough (Task 3.4, research sections 16 and 17). All offscreen: no test opens a window.

namespace
{
    const juce::String mtInline =
        "root = MetricIndicatorInline(\"$12,400\", \"vs last month\", {direction: \"up\", value: 12.5})\n";

    const juce::String mtStruck =
        "root = MetricIndicatorWithStrikethrough(\"$9,000\", \"per seat\", \"$12,000\", {direction: \"down\", value: 25})\n";

    MetricView* mtView (FmHarness& h, const char* name = "root")  { return dynamic_cast<MetricView*> (h.at (name)); }

    juce::String mtProgram (const juce::String& direction, const juce::String& value)
    {
        return "root = MetricIndicatorInline(\"7\", \"x\", {direction: \"" + direction + "\", value: " + value + "})\n";
    }

    juce::String mtTrend (const juce::String& direction, const juce::String& value)
    {
        FmHarness h;
        h.load (mtProgram (direction, value));
        auto* v = mtView (h);
        return v != nullptr ? v->trendText() : juce::String ("<no component>");
    }

    MetricTone mtTone (const juce::String& direction, const juce::String& value)
    {
        FmHarness h;
        h.load (mtProgram (direction, value));
        auto* v = mtView (h);
        return v != nullptr ? v->trendTone() : MetricTone::none;
    }

    juce::Image mtRender (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    bool mtSameImage (const juce::Image& a, const juce::Image& b)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
            return false;

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return false;

        return true;
    }

    /** The test's own font for a 14 px metric text (never read back from the component). */
    juce::Font mtSmallFont()
    {
        return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultSansSerifFontName()).withPointHeight (14.0f))
            .withExtraKerningFactor (-0.01f);
    }

    double mtContrast (juce::Colour a, juce::Colour b)
    {
        const auto la = fmLuminance (a), lb = fmLuminance (b);
        return (std::max (la, lb) + 0.05) / (std::min (la, lb) + 0.05);
    }

    /** The panel pixel just inside `r` (a rectangle in `c`'s coordinates). */
    juce::Colour mtGround (FmHarness& h, juce::Component& c, const juce::Image& panelImage, juce::Rectangle<int> r)
    {
        const auto p = h.panel.getLocalArea (&c, r).getPosition();
        return panelImage.getPixelAt (p.x + 1, p.y + 1);
    }
}

struct MetricTests : juce::UnitTest
{
    MetricTests() : juce::UnitTest ("Metric", "render") {}

    void runTest() override
    {
        beginTest ("numbersPrintAsJavaScriptWould");
        {
            expectEquals (mtTrend ("up", "12.5"), juce::String ("+12.5%"), "12.5 prints 12.5, not 12.500000");
            expectEquals (mtTrend ("up", "3"), juce::String ("+3%"), "3 prints 3, no trailing .0");
            expectEquals (mtTrend ("down", "2.25"), juce::String ("-2.25%"), "a down trend gets a minus sign from the component");
            expectEquals (mtTrend ("down", "0.1"), juce::String ("-0.1%"), "0.1 prints 0.1");
            expectEquals (mtTrend ("up", "0"), juce::String ("+0%"), "zero prints +0%");
            expectEquals (mtTrend ("up", "1000000"), juce::String ("+1000000%"), "no digit grouping");
            expectEquals (mtTrend ("up", "1e21"), juce::String ("+1e+21%"), "JS switches to exponent form at 1e21");

            // NaN and Infinity cannot be written as literals; the formatter takes any double, so test through the evaluator's own function
            // and through a component handed the value directly.
            expectEquals (lang::toJsString (juce::var (std::numeric_limits<double>::quiet_NaN())), juce::String ("NaN"));
            expectEquals (lang::toJsString (juce::var (std::numeric_limits<double>::infinity())), juce::String ("Infinity"));
            expectEquals (lang::toJsString (juce::var (-std::numeric_limits<double>::infinity())), juce::String ("-Infinity"));
        }

        beginTest ("inlineShowsValueTrendSubtext");
        {
            FmHarness h;
            h.load (mtInline);
            auto* v = mtView (h);
            expect (v != nullptr, "the component exists and is a MetricView");

            if (v != nullptr)
            {
                expectEquals (v->valueText(), juce::String ("$12,400"));
                expectEquals (v->trendText(), juce::String ("+12.5%"));
                expectEquals (v->subtextText(), juce::String ("vs last month"));
                expectEquals (v->previousText(), juce::String(), "the inline variant has no previous value");
                expect (! v->strikeLine().has_value(), "and nothing is struck");
                expect (h.at ("root")->getPreferredHeight (420) > 0, "it has a height");
            }
        }

        beginTest ("toneComesFromTheTrend");
        {
            expect (mtTone ("up", "12.5") == MetricTone::success, "up is success");
            expect (mtTone ("down", "12.5") == MetricTone::danger, "down is danger");
            expect (mtTone ("up", "0") == MetricTone::neutral, "zero is neutral, whichever way it points");
            expect (mtTone ("down", "0") == MetricTone::neutral, "zero down is neutral too");
            expect (mtTone ("sideways", "4") == MetricTone::none, "an unknown direction drops the trend");

            FmHarness h;
            h.load (mtProgram ("up", "5"));
            auto* c = h.at ("root");
            auto* v = mtView (h);
            expect (c != nullptr && v != nullptr, "mounted");

            if (c != nullptr && v != nullptr)
            {
                const auto success = v->trendInk();
                h.load (mtProgram ("down", "5"));
                expect (v->trendInk() != success, "success and danger inks differ");
                expect (success.getAlpha() == 255, "an opaque ink");
            }
        }

        beginTest ("absentPartsAreOmitted");
        {
            FmHarness h;
            h.load ("root = MetricIndicatorInline(\"42\")\n");
            auto* v = mtView (h);
            expect (v != nullptr, "value alone renders");

            if (v != nullptr)
            {
                expectEquals (v->trendText(), juce::String());
                expectEquals (v->subtextText(), juce::String());
                expect (v->trendTone() == MetricTone::none, "no trend, no tone");
                expect (v->subtextBounds().isEmpty(), "no subtext box");
            }
        }

        beginTest ("struckVariantLayout");
        {
            FmHarness h;
            h.load (mtStruck);
            auto* v = mtView (h);
            auto* c = h.at ("root");
            expect (v != nullptr && c != nullptr, "mounted");

            if (v != nullptr && c != nullptr)
            {
                c->setSize (420, c->getPreferredHeight (420));
                expectEquals (v->valueText(), juce::String ("$9,000"));
                expectEquals (v->previousText(), juce::String ("$12,000"));
                expectEquals (v->trendText(), juce::String ("-25%"));
                expect (v->trendTone() == MetricTone::danger, "down is danger");

                // The subtext is on its own line, below the row.
                const auto sub = v->subtextBounds();
                expect (! sub.isEmpty(), "subtext shown");
                expect (sub.getY() > (int) v->previousBaselineY(), "the subtext sits below the row's baseline");
            }
        }

        beginTest ("strikeLineIsPositionedFromFontMetrics");
        {
            FmHarness h;
            h.load (mtStruck);
            auto* v = mtView (h);
            auto* c = h.at ("root");
            expect (v != nullptr && c != nullptr, "mounted");

            if (v != nullptr && c != nullptr)
            {
                c->setSize (420, c->getPreferredHeight (420));
                const auto line = v->strikeLine();
                expect (line.has_value(), "the struck previous value has a strike line");

                if (line)
                {
                    const auto baseline = v->previousBaselineY(), ascent = v->previousAscent();
                    expect (ascent > 0.0f, "the font has an ascent");
                    expect (juce::approximatelyEqual (line->getStartY(), line->getEndY()), "the line is horizontal");
                    expect (line->getStartY() <= baseline - 0.2f * ascent && line->getStartY() >= baseline - 0.6f * ascent,
                            "it crosses the glyphs between the baseline and the x-height: y " + juce::String (line->getStartY())
                                + " baseline " + juce::String (baseline) + " ascent " + juce::String (ascent));

                    const auto font = juce::Font (juce::FontOptions().withName (juce::Font::getDefaultSansSerifFontName()).withPointHeight (14.0f))
                                          .withExtraKerningFactor (-0.01f);
                    const auto width = juce::GlyphArrangement::getStringWidth (font, "$12,000");
                    expectWithinAbsoluteError (line->getLength(), width, 2.0f, "the line is as long as the text");
                    expect (line->getStartX() >= 0.0f && line->getEndX() <= (float) c->getWidth(), "inside the component");
                }

            }
        }

        beginTest ("strikeFollowsEveryWrappedLine");
        {
            FmHarness h;
            h.load ("root = MetricIndicatorWithStrikethrough(\"$9\", \"x\", \"$12,000 per seat billed yearly\")\n");
            auto* v = mtView (h);
            auto* c = h.at ("root");
            expect (v != nullptr && c != nullptr, "mounted");

            if (v != nullptr && c != nullptr)
            {
                c->setSize (80, c->getPreferredHeight (80));
                const auto box = v->previousBounds();
                const auto lines = v->strikeLines();

                // The expected lines come from the test's own font, laid out at the label's width.
                const auto font = mtSmallFont();
                juce::GlyphArrangement glyphs;
                glyphs.addFittedText (font, "$12,000 per seat billed yearly", 0.0f, 0.0f, (float) box.getWidth(), 1.0e6f,
                                      juce::Justification::topLeft, 1000000, 1.0f);
                std::set<int> baselines;

                for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
                    baselines.insert (juce::roundToInt (glyphs.getGlyph (i).getBaselineY() * 16.0f));

                expect (baselines.size() >= 2, "the text wraps at 80 px");
                expectEquals ((int) lines.size(), (int) baselines.size(), "one strike per wrapped line");
                const auto pad = std::max (0, (int) std::floor (14.0f * 1.5f + 0.5f) - (int) std::ceil (font.getHeight()));
                int n = 0;

                for (const auto key : baselines)
                {
                    if (n >= (int) lines.size())
                        break;

                    const auto baseline = (float) box.getY() + (float) (pad / 2) + (float) key / 16.0f;
                    const auto& line = lines[(size_t) n++];
                    expect (line.getStartY() <= baseline - 0.2f * font.getAscent() && line.getStartY() >= baseline - 0.6f * font.getAscent(),
                            "line " + juce::String (n) + " crosses its own glyphs: y " + juce::String (line.getStartY()) + " baseline " + juce::String (baseline));
                    expect (line.getStartX() >= (float) box.getX() && line.getEndX() <= (float) box.getRight(), "and stays inside the label's width");
                }

                // The pixels: with the strike off versus on, the render differs only along the bands, and along every band.
                v->setStrikeDrawn (false);
                const auto off = mtRender (*c);
                v->setStrikeDrawn (true);
                const auto on = mtRender (*c);
                std::vector<int> perBand (lines.size(), 0);
                int outside = 0;

                for (int y = 0; y < on.getHeight(); ++y)
                    for (int x = 0; x < on.getWidth(); ++x)
                    {
                        if (on.getPixelAt (x, y) == off.getPixelAt (x, y))
                            continue;

                        bool inBand = false;

                        for (size_t i = 0; i < lines.size(); ++i)
                            if (std::abs ((float) y + 0.5f - lines[i].getStartY()) <= 1.5f && (float) x >= lines[i].getStartX() - 1.0f
                                && (float) x <= lines[i].getEndX() + 1.0f)
                            {
                                ++perBand[i];
                                inBand = true;
                            }

                        outside += inBand ? 0 : 1;
                    }

                expectEquals (outside, 0, "no pixel differs outside the strike bands");

                for (size_t i = 0; i < lines.size(); ++i)
                    expect ((float) perBand[i] >= 0.8f * lines[i].getLength(), "band " + juce::String ((int) i) + " is inked along its length: "
                                                                                    + juce::String (perBand[i]) + " of " + juce::String (lines[i].getLength()));
            }
        }

        beginTest ("wrappedRowsKeepTheGap");
        {
            FmHarness h;
            h.load (mtStruck.replace ("\"$12,000\"", "\"$12,000\"").replace ("\"per seat\", ", "\"x\", "));
            auto* v = mtView (h);
            auto* c = h.at ("root");

            if (v != nullptr && c != nullptr)
            {
                c->setSize (60, c->getPreferredHeight (60));
                const auto prev = v->previousBounds(), trend = v->trendBounds();
                expect (trend.getY() > prev.getBottom(), "the trend wrapped below the previous value");
                expectEquals (trend.getY() - prev.getBottom(), 7, "6 px row gap plus the 1 px bottom margin of the previous value's line");
            }
        }

        beginTest ("numbersThroughTheComponent");
        {
            expectEquals (mtTrend ("up", "-0"), juce::String ("+0%"), "-0 prints 0 as JS does");
            expect (mtTone ("up", "-0") == MetricTone::neutral, "and is neutral");
            expectEquals (mtTrend ("up", "1e-7"), juce::String ("+1e-7%"), "JS switches to exponent form below 1e-6");
            expect (mtTone ("up", "1e-7") == MetricTone::success, "a tiny rise is still a rise");

            // The language has no NaN or Infinity literal (0/0 and 1/0 evaluate to 0), so hand the component the numbers directly.
            FmHarness h;
            h.load (mtInline);
            auto* c = h.at ("root");
            auto* v = mtView (h);
            expect (c != nullptr && v != nullptr, "mounted");

            if (c != nullptr && v != nullptr)
            {
                const auto push = [&] (const juce::String& direction, double amount)
                {
                    auto* trend = new juce::DynamicObject();
                    trend->setProperty ("direction", direction);
                    trend->setProperty ("value", amount);
                    auto* props = new juce::DynamicObject();
                    props->setProperty ("value", "1");
                    props->setProperty ("trend", juce::var (trend));
                    c->update ({ juce::var (props), {} }, {});
                };

                push ("up", std::numeric_limits<double>::quiet_NaN());
                expectEquals (v->trendText(), juce::String ("+NaN%"), "NaN prints by name");
                expect (v->trendTone() == MetricTone::neutral, "NaN is neutral");
                push ("down", std::numeric_limits<double>::infinity());
                expectEquals (v->trendText(), juce::String ("-Infinity%"), "Infinity prints by name");
                expect (v->trendTone() == MetricTone::danger, "and keeps its direction's tone");
            }
        }

        beginTest ("themeSwitchRebuildsToneColoursInPlace");
        {
            FmHarness h;
            h.load (mtProgram ("up", "5"));
            auto* c = h.at ("root");
            auto* v = mtView (h);
            expect (c != nullptr && v != nullptr, "mounted");

            if (c != nullptr && v != nullptr)
            {
                h.panel.setTheme (theme::Theme::light);
                h.panel.flushForTesting();
                const auto lightInk = v->trendInk();
                expect (lightInk == theme::themeOf (*c).success.ink, "light: the success token's ink");
                h.panel.setTheme (theme::Theme::dark);
                h.panel.flushForTesting();
                expect (h.at ("root") == c, "the instance survives the switch");
                expect (v->trendInk() == theme::themeOf (*c).success.ink, "dark: the dark success token's ink");
                expect (v->trendInk() != lightInk, "and it changed");
            }
        }

        beginTest ("trendAndSubtextMeetContrastInEveryTheme");
        {
            const juce::String programs[] = { mtProgram ("up", "5"), mtProgram ("down", "5"), mtProgram ("up", "0") };

            for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast })
                for (const auto& program : programs)
                {
                    FmHarness h;
                    h.panel.setTheme (th);
                    h.load (program);
                    auto* c = h.at ("root");
                    auto* v = mtView (h);

                    if (c == nullptr || v == nullptr)
                        continue;

                    const auto floor = th == theme::Theme::highContrast ? 7.0 : 4.5;
                    const auto image = mtRender (h.panel);
                    const auto trendGround = mtGround (h, *c, image, v->trendBounds());
                    const auto subGround = mtGround (h, *c, image, v->subtextBounds());
                    const auto name = juce::String (th == theme::Theme::light ? "light" : th == theme::Theme::dark ? "dark" : "highContrast");
                    expect (mtContrast (v->trendInk(), trendGround) >= floor, name + " trend " + v->trendText() + ": " + juce::String (mtContrast (v->trendInk(), trendGround)));
                    expect (mtContrast (v->subtextInk(), subGround) >= floor, name + " subtext: " + juce::String (mtContrast (v->subtextInk(), subGround)));
                }
        }

        beginTest ("inlineHasNoStrikeAndSubtextStaysInTheRowWhenItFits");
        {
            FmHarness h;
            h.load (mtInline);
            auto* v = mtView (h);
            auto* c = h.at ("root");

            if (v != nullptr && c != nullptr)
            {
                c->setSize (420, c->getPreferredHeight (420));
                const auto narrow = c->getPreferredHeight (420), wrapped = c->getPreferredHeight (60);
                expect (wrapped > narrow, "a narrow width wraps the row onto more lines (flex-wrap)");
                expect (narrow < 40, "at 420 px value, trend and subtext share one line");
            }
        }

        beginTest ("reparseKeepsTheComponentAndItsLayout");
        {
            FmHarness h;
            h.load (mtStruck);
            auto* before = h.at ("root");
            auto* v = mtView (h);
            expect (before != nullptr && v != nullptr, "mounted");

            if (before != nullptr && v != nullptr)
            {
                before->setSize (420, before->getPreferredHeight (420));
                const auto bounds = before->getBounds();
                const auto line = *v->strikeLine();
                const auto image = mtRender (*before);

                for (int i = 0; i < 1000; ++i)
                    h.patch (mtStruck);

                expect (h.at ("root") == before, "one component survives 1,000 re-parses");
                expect (before->getBounds() == bounds, "bounds unchanged");
                expect (v->strikeLine().has_value() && v->strikeLine()->getStart() == line.getStart() && v->strikeLine()->getEnd() == line.getEnd(),
                        "the strike line is where it was");
                expect (mtSameImage (image, mtRender (*before)), "the painted image is identical");

                h.patch ("root = MetricIndicatorWithStrikethrough(\"$8,000\", \"per seat\", \"$12,000\", {direction: \"up\", value: 3})\n");
                expect (h.at ("root") == before, "an edit updates in place");
                expectEquals (v->valueText(), juce::String ("$8,000"));
                expect (v->trendTone() == MetricTone::success, "and the tone follows");
            }
        }

        beginTest ("clearingPreviousValueClearsTheStrike");
        {
            FmHarness h;
            h.load (mtStruck);
            auto* v = mtView (h);
            auto* c = h.at ("root");

            if (v != nullptr && c != nullptr)
            {
                expect (v->strikeLine().has_value(), "the struck program has a strike");
                h.patch ("root = MetricIndicatorWithStrikethrough(\"$9,000\")\n");
                expect (h.at ("root") == c, "same component");
                expect (! v->strikeLine().has_value(), "no previous value, no strike");
                expectEquals (v->previousText(), juce::String());
                expectEquals (v->trendText(), juce::String(), "the old trend is gone too");
                expectEquals (v->subtextText(), juce::String(), "and the old subtext");
            }
        }

        // M5 integration (MOO-952): the inline variant has no previous value, but its label was shown with no area for good.
        beginTest ("everyShownLabelHasABox");
        {
            for (const auto& program : { mtInline, mtStruck, juce::String ("root = MetricIndicatorInline(\"42\")\n") })
            {
                FmHarness h;
                h.load (program);
                auto* c = h.at ("root");
                expect (c != nullptr, "mounted");

                if (c != nullptr)
                    for (auto* child : c->getChildren())
                        expect (! child->isVisible() || ! child->getBounds().isEmpty(),
                                program.trim() + ": a shown label at " + child->getBounds().toString());
            }
        }
    }
};

static MetricTests metricTests;
