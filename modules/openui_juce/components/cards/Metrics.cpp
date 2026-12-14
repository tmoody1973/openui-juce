#include "Metrics.h"
#include "../Shared.h"

#include <map>

// MetricIndicatorInline and MetricIndicatorWithStrikethrough (Task 3.4; research sections 16 and 17).
//
// Inline: one wrapping row, items on a shared baseline, 4 px apart: value, trend, subtext.
// Struck: a wrapping row, items on the bottom edge, 6 px apart: value, previousValue (struck), trend; the subtext is its own line 2 px
// below. Type: value is "number heavy" (16 px, heavy); trend, previousValue and subtext are 14 px (research 16.4, 16.5, 17.2).
//
// The trend sign is the component's: up prints "+n%", down "-n%", n printed as JavaScript prints a number (lang::toJsString: 12.5 is
// "12.5", 3 is "3", NaN and Infinity by name, no integer cast anywhere). Tone follows the direction (up success, down danger) and falls
// to neutral when n is zero or NaN: "no change" is neither good nor bad (Ruling 8). The tones are theme tokens read at paint time through
// ToneLabel, so a theme switch reaches the live component. The reference draws no arrow (16.4).
//
// The strike is drawn by hand: JUCE has no text-decoration. It is a 1 px line across the text's measured width, a fixed fraction of the
// font's ascent above the baseline (about where a line-through crosses the x-height), in the struck text's own secondary ink.

namespace openui::render::cards
{
    namespace
    {
        constexpr int metricInlineGap = 4, metricStruckGap = 6, metricStruckColumnGap = 2, metricRaisedBottom = 1;
        constexpr float metricStrikeRise = 0.35f;   // of the ascent, above the baseline

        bool metricIsNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        /** The trend's tone for a direction and a value. Zero and NaN are neutral. */
        MetricTone metricToneFor (bool up, double value)
        {
            if (std::isnan (value) || juce::exactlyEqual (value, 0.0))
                return MetricTone::neutral;

            return up ? MetricTone::success : MetricTone::danger;
        }
    }

    class MetricIndicatorComponent final : public RenderedComponent, public InkProbe, public MetricView
    {
    public:
        explicit MetricIndicatorComponent (bool struckVariant)
            : struck (struckVariant), value (textBodyDefaultHeavy), previous (textBodySm), trend (textBodySm), subtext (textBodySm)
        {
            for (auto* run : { &value, &previous, &trend, &subtext })
                addAndMakeVisible (run->label);

            previous.present = trend.present = subtext.present = false;
            previous.label.setVisible (struck);   // the inline variant never lays it out (rowRuns), so it is never shown
        }

        void update (const ComponentProps& p, const RenderContext&) override
        {
            value.setText (textProp (p, "value"));
            value.label.clearTone();

            subtext.setText (textProp (p, "subtext"));
            subtext.present = subtext.text.isNotEmpty();
            subtext.label.setSecondary();

            // Every slot is set or cleared on every update: nothing of an earlier program stays behind.
            previous.setText (struck ? textProp (p, "previousValue") : juce::String());
            previous.present = previous.text.isNotEmpty();
            previous.label.setSecondary();

            applyTrend (p.props["trend"]);
            changed();
        }

        void resized() override  { place (getWidth(), true); }

        int getPreferredHeight (int width) override  { return place (width, false); }

        int getPreferredWidth (int maxWidth) override
        {
            int row = 0, shown = 0;

            for (auto* run : rowRuns())
                if (run->present)
                    row += (shown++ > 0 ? rowGap() : 0) + run->naturalWidth();

            if (struck && subtext.present)
                row = std::max (row, subtext.naturalWidth());

            return std::min (row, std::max (0, maxWidth));
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (! strikeDrawn)
                return;

            g.setColour (theme::secondaryInkOf (*this));

            for (const auto& line : strikeLines())
                g.drawLine (line, 1.0f);
        }

        //==========================================================================
        std::optional<juce::Colour> paintedInk() const override  { return value.label.findColour (juce::Label::textColourId); }
        bool isSecondary() const override  { return false; }
        bool textInChildren() const override  { return true; }

        juce::String valueText() const override     { return value.text; }
        juce::String trendText() const override     { return trend.present ? trend.text : juce::String(); }
        juce::String previousText() const override  { return previous.present ? previous.text : juce::String(); }
        juce::String subtextText() const override   { return subtext.present ? subtext.text : juce::String(); }
        MetricTone trendTone() const override  { return trend.present ? tone : MetricTone::none; }
        juce::Colour trendInk() const override  { return trend.label.findColour (juce::Label::textColourId); }
        juce::Colour subtextInk() const override  { return subtext.label.findColour (juce::Label::textColourId); }
        juce::Rectangle<int> trendBounds() const override  { return trend.present ? trend.label.getBounds() : juce::Rectangle<int>(); }
        juce::Rectangle<int> previousBounds() const override  { return previous.present ? previous.label.getBounds() : juce::Rectangle<int>(); }
        void setStrikeDrawn (bool drawn) override  { strikeDrawn = drawn; repaint(); }
        juce::Rectangle<int> subtextBounds() const override  { return subtext.present ? subtext.label.getBounds() : juce::Rectangle<int>(); }

        float previousAscent() const override  { return previous.font.getAscent(); }

        float previousBaselineY() const override
        {
            return (float) previous.label.getY() + (float) (previous.padding() / 2) + previousAscent();
        }

        std::optional<juce::Line<float>> strikeLine() const override
        {
            const auto lines = strikeLines();
            return lines.empty() ? std::nullopt : std::optional<juce::Line<float>> (lines.front());
        }

        /** One line per wrapped line of the text, laid out as Label draws it (the same addFittedText TextRun measures with), each from
            its first glyph to its last, never past the label's box. */
        std::vector<juce::Line<float>> strikeLines() const override
        {
            std::vector<juce::Line<float>> out;

            if (! previous.present)
                return out;

            const auto box = previous.label.getBounds();
            juce::GlyphArrangement glyphs;
            glyphs.addFittedText (previous.font, previous.text, 0.0f, 0.0f, (float) std::max (1, box.getWidth()), 1.0e6f,
                                  juce::Justification::topLeft, 1000000, 1.0f);

            struct Extent { float baseline, left, right; };
            std::map<int, Extent> byBaseline;   // keyed like TextRun::lineCount, so the lines agree with the height

            for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
            {
                const auto& g = glyphs.getGlyph (i);
                const auto key = juce::roundToInt (g.getBaselineY() * 16.0f);
                auto found = byBaseline.find (key);

                if (found == byBaseline.end())
                    byBaseline[key] = { g.getBaselineY(), g.getLeft(), g.getRight() };
                else
                {
                    found->second.left = std::min (found->second.left, g.getLeft());
                    found->second.right = std::max (found->second.right, g.getRight());
                }
            }

            const auto top = (float) (box.getY() + previous.padding() / 2);

            for (const auto& entry : byBaseline)
            {
                const auto& e = entry.second;
                const auto y = top + e.baseline - metricStrikeRise * previousAscent();
                out.emplace_back ((float) box.getX() + e.left, y, std::min ((float) box.getRight(), (float) box.getX() + e.right), y);
            }

            return out;
        }

    private:
        void applyTrend (const juce::var& spec)
        {
            const auto direction = spec["direction"].toString();
            const auto amount = spec["value"];
            const bool valid = (direction == "up" || direction == "down") && metricIsNumber (amount);
            trend.present = valid;

            if (! valid)
            {
                trend.setText ({});
                tone = MetricTone::none;
                return;
            }

            const bool up = direction == "up";
            trend.setText ((up ? "+" : "-") + lang::toJsString (amount) + "%");
            tone = metricToneFor (up, (double) amount);

            if (tone == MetricTone::neutral)       trend.label.setRole (&theme::Tokens::neutral);
            else if (tone == MetricTone::success)  trend.label.setRole (&theme::Tokens::success);
            else                                   trend.label.setRole (&theme::Tokens::danger);
        }

        int rowGap() const  { return struck ? metricStruckGap : metricInlineGap; }

        std::vector<TextRun*> rowRuns()
        {
            if (struck)
                return { &value, &previous, &trend };

            return { &value, &trend, &subtext };
        }

        /** Lays the content out at `width` and returns its height; moves the labels only when `apply`. The row wraps like a CSS flex-wrap
            row: an item that does not fit starts a new line, and items on a line share a baseline (inline) or the bottom edge (struck). */
        int place (int width, bool apply)
        {
            width = std::max (1, width);
            int y = 0;
            std::vector<TextRun*> line;
            int lineWidth = 0;
            bool anyLine = false;

            const auto flush = [&]
            {
                if (line.empty())
                    return;

                y += (anyLine ? rowGap() : 0) + placeLine (line, y, width, apply);   // the gap runs on both axes
                anyLine = true;
                line.clear();
                lineWidth = 0;
            };

            for (auto* run : rowRuns())
            {
                if (apply)
                    run->label.setVisible (run->present);

                if (! run->present)
                    continue;

                const auto w = std::min (run->naturalWidth(), width);

                if (! line.empty() && lineWidth + rowGap() + w > width)
                    flush();

                lineWidth += (line.empty() ? 0 : rowGap()) + w;
                line.push_back (run);
            }

            flush();

            if (struck)
            {
                if (apply)
                    subtext.label.setVisible (subtext.present);

                if (subtext.present)
                {
                    y += anyLine ? metricStruckColumnGap : 0;
                    y += apply ? dcPlace (subtext, 0, y, width) : subtext.heightAt (width);
                }
            }

            return y;
        }

        /** One flex line: returns its height. */
        int placeLine (const std::vector<TextRun*>& line, int top, int width, bool apply)
        {
            struct Slot { TextRun* run; int w, h, mb; };
            std::vector<Slot> slots;

            for (auto* run : line)
            {
                const auto w = std::min (run->naturalWidth(), width);
                slots.push_back ({ run, w, run->heightAt (w), struck && run != &value ? metricRaisedBottom : 0 });
            }

            // Inline: baseline alignment. Struck: flex-end (the bottom edges, less each item's 1 px bottom margin).
            int rowBaseline = 0, rowHeight = 0;

            for (const auto& s : slots)
            {
                rowBaseline = std::max (rowBaseline, baselineOf (*s.run));
                rowHeight = std::max (rowHeight, s.h + s.mb);
            }

            int height = struck ? rowHeight : 0;

            if (! struck)
                for (const auto& s : slots)
                    height = std::max (height, rowBaseline - baselineOf (*s.run) + s.h);

            if (apply)
            {
                int x = 0;

                for (const auto& s : slots)
                {
                    const auto offset = struck ? height - s.h - s.mb : rowBaseline - baselineOf (*s.run);
                    dcPlace (*s.run, x, top + offset, s.w);
                    x += s.w + rowGap();
                }
            }

            return height;
        }

        static int baselineOf (const TextRun& run)  { return run.padding() / 2 + (int) std::ceil (run.font.getAscent()); }

        void changed()
        {
            resized();
            invalidatePreferredSize();
            repaint();
        }

        bool struck;
        TextRun value, previous, trend, subtext;
        MetricTone tone = MetricTone::none;
        bool strikeDrawn = true;
    };
}
