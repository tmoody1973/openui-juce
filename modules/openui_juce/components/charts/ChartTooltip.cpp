#include "ChartFrame.h"
#include "ChartFrameParts.h"

// ChartFrame's tooltip (research 0.4): the data tooltip, and the full text of a cut x label (CondensedXAxis.tsx).
namespace openui::render::charts
{
    using namespace frameparts;

    namespace
    {
        /** The full text of a cut x label, wrapped to the tooltip's inner width (the reference's LabelTooltip). */
        juce::TextLayout frameTipLabelLayout (const juce::String& text, float width, juce::Colour ink)
        {
            juce::AttributedString s;
            s.append (text, chartLabelFont(), ink);
            juce::TextLayout layout;
            layout.createLayout (s, width);
            return layout;
        }
    }

    std::vector<juce::String> ChartFrame::tooltipText() const
    {
        if (const auto label = cutLabelHovered())
            return { label->full };

        if (! hover.valid())
            return {};

        auto items = tooltipItems (hover);
        std::vector<juce::String> out { tooltipTitle (hover) };
        const auto total = items.size();

        if (total > frameTipCollapseOver)
            items.resize (frameTipCollapsedRows);

        for (const auto& i : items)
            out.push_back (i.name + " " + i.value);

        if (total > frameTipCollapseOver)
            out.push_back ("Click to view all " + juce::String ((int) (total - frameTipCollapsedRows)));

        return out;
    }

    juce::Rectangle<int> ChartFrame::tooltipBounds() const
    {
        if (getWidth() <= 0 || getHeight() <= 0)
            return {};

        if (const auto label = cutLabelHovered())
        {
            const auto widest = frameTextWidth (chartLabelFont(), label->full);
            const auto inner = juce::jlimit (frameTipMin, frameTipMax, std::ceil (widest) + frameTipPad * 2.0f) - frameTipPad * 2.0f;
            const auto layout = frameTipLabelLayout (label->full, std::min ((float) getWidth() - frameTipPad * 2.0f, inner), {});
            return placeTooltip (widest, layout.getHeight() + frameTipPad * 2.0f);
        }

        if (! hover.valid() || data.empty() || getWidth() <= 0 || getHeight() <= 0)
            return {};

        const auto font = chartLabelFont();
        auto items = tooltipItems (hover);
        const auto total = items.size();
        const bool collapsed = total > frameTipCollapseOver;

        if (collapsed)
            items.resize (frameTipCollapsedRows);

        const bool stacked = items.size() <= 2;
        auto widest = frameTextWidth (font, tooltipTitle (hover));
        float h = frameTipPad * 2.0f + frameLine;

        for (const auto& i : items)
        {
            const auto name = frameTextWidth (font, i.name), value = frameTextWidth (font, i.value);
            widest = std::max (widest, frameSwatchWidth (markIsPlain (i.series)) + frameSwatchText + (stacked ? std::max (name, value) : name + frameEntryGap + value));
            h += frameTipRowGap + (stacked ? 2.0f * frameLine : frameLine);
        }

        if (collapsed)
            h += frameTipRowGap + frameLine;

        return placeTooltip (widest, h);
    }

    juce::Rectangle<int> ChartFrame::placeTooltip (float widest, float height) const
    {
        const auto W = (float) getWidth(), H = (float) getHeight();
        const auto w = std::min (W, juce::jlimit (frameTipMin, frameTipMax, std::ceil (widest) + frameTipPad * 2.0f));
        const auto h = std::min (H, std::ceil (height));

        if (const auto anchor = hover.valid() ? tooltipAnchor (hover) : std::nullopt)
        {
            // placement "top", offset 20: centred over the anchor, flipped below it when it would leave the top; then shifted inside
            auto y = std::floor (anchor->y - frameTipOffset - h);

            if (y < 0.0f)
                y = std::ceil (anchor->y + frameTipOffset);

            const auto x = juce::jlimit (0.0f, W - w, std::floor (anchor->x - w / 2.0f));
            const auto margin = H - h >= 2.0f * frameTipShift ? frameTipShift : 0.0f;
            return juce::Rectangle<float> (x, juce::jlimit (margin, H - h - margin, y), w, h).toNearestInt();
        }

        // placement right-start, offset 20; flip to the left when it does not fit; then shift inside, 8 px clear of the edges
        auto x = std::ceil (hoverPoint.x + frameTipOffset);

        if (x + w > W)
            x = std::floor (hoverPoint.x - frameTipOffset - w);

        x = juce::jlimit (0.0f, W - w, x);
        const auto margin = H - h >= 2.0f * frameTipShift ? frameTipShift : 0.0f;
        const auto y = juce::jlimit (margin, H - h - margin, std::floor (hoverPoint.y));
        return juce::Rectangle<float> (x, y, w, h).toNearestInt();
    }

    void ChartFrame::paintTooltip (juce::Graphics& g)
    {
        const auto box = tooltipBounds().toFloat();

        if (box.isEmpty())
            return;

        const auto& k = theme::themeOf (*this);
        juce::Graphics::ScopedSaveState state (g);
        g.setColour (k.field);
        g.fillRoundedRectangle (box, k.radiusLarge);
        g.setColour (k.border);
        g.drawRoundedRectangle (box.reduced (0.5f), k.radiusLarge, 1.0f);
        g.reduceClipRegion (box.reduced (1.0f).toNearestInt());

        if (const auto label = cutLabelHovered())
        {
            const auto inner = box.reduced (frameTipPad);
            frameTipLabelLayout (label->full, inner.getWidth(), k.ink).draw (g, inner);
            return;
        }

        const auto font = chartLabelFont();
        auto items = tooltipItems (hover);
        const auto total = items.size();
        const bool collapsed = total > frameTipCollapseOver;

        if (collapsed)
            items.resize (frameTipCollapsedRows);

        const bool stacked = items.size() <= 2;
        g.setFont (font);

        auto inner = box.reduced (frameTipPad);
        g.setColour (k.ink);
        g.drawText (tooltipTitle (hover), inner.removeFromTop (frameLine), juce::Justification::centredLeft, true);

        for (const auto& i : items)
        {
            inner.removeFromTop (frameTipRowGap);
            auto row = inner.removeFromTop (stacked ? 2.0f * frameLine : frameLine);
            const auto swatch = row.removeFromLeft (frameSwatchWidth (markIsPlain (i.series)));
            paintSwatch (g, swatch.withHeight (frameLine), i.series);   // the series mark in high contrast, as the legends
            row.removeFromLeft (frameSwatchText);

            if (stacked)
            {
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (i.name, row.removeFromTop (frameLine), juce::Justification::centredLeft, true);
                g.setColour (k.ink);
                g.drawText (i.value, row, juce::Justification::centredLeft, true);
            }
            else
            {
                const auto valueW = std::min (row.getWidth() / 2.0f, std::ceil (frameTextWidth (font, i.value)));
                g.setColour (k.ink);
                g.drawText (i.value, row.removeFromRight (valueW), juce::Justification::centredRight, true);
                g.setColour (theme::secondaryInkOf (*this));
                g.drawText (i.name, row.withTrimmedRight (frameEntryGap), juce::Justification::centredLeft, true);
            }
        }

        if (collapsed)
        {
            inner.removeFromTop (frameTipRowGap);
            g.setColour (theme::secondaryInkOf (*this));
            g.drawText ("Click to view all " + juce::String ((int) (total - frameTipCollapsedRows)), inner.removeFromTop (frameLine),
                        juce::Justification::centredLeft, true);
        }
    }
}
