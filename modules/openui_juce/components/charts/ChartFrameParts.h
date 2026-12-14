#pragma once

#include <algorithm>
#include <cmath>

#include "ChartFrame.h"

// The sizes and drawing helpers ChartFrame.cpp, ChartLegend.cpp and ChartTooltip.cpp share. Private to those three files;
// the names keep a `frame` prefix because the module is one unity build.
namespace openui::render::charts::frameparts
{
    inline constexpr float frameMarginTop = 10.0f;      // CHART_MARGIN_TOP
    inline constexpr float frameLine = 15.0f;           // label extra-small: 12 px at 1.25
    inline constexpr float frameYTitleBlock = frameLine + 8.0f, frameXTitleBlock = frameLine + 4.0f;
    inline constexpr float frameLegendGap = 12.0f, frameBesideGap = 20.0f;
    inline constexpr int frameBesideFrom = 400;         // ChartWithStackedLegend: side by side from this width
    inline constexpr float frameSwatch = 10.0f, frameMarkedSwatch = 18.0f, frameSwatchText = 6.0f, frameEntryGap = 12.0f;
    inline constexpr float frameRowItem = 16.0f, frameRowGap = 6.0f;
    inline constexpr float frameStackedRow = 32.0f;     // StackedLegend row height, padding 4 x 8
    inline constexpr int frameStackedLimit = 6;         // LEGEND_ITEM_LIMIT
    inline constexpr float frameTipMin = 128.0f, frameTipMax = 240.0f, frameTipPad = 6.0f, frameTipOffset = 20.0f;
    inline constexpr float frameTipShift = 8.0f, frameTipRowGap = 4.0f;
    inline constexpr size_t frameTipCollapseOver = 10, frameTipCollapsedRows = 5;
    inline constexpr float frameHiddenOpacity = 0.3f;
    inline constexpr float frameHoverBrightness = 1.08f;   // polarUtils.ts:18-29 getSliceStyle: filter brightness(1.08)
    inline constexpr float frameSeparatorHeight = 1.0f;    // separator.css: .openui-separator[data-orientation=horizontal] height 1px

    /** CSS filter: brightness(f) scales every RGB channel by f and clamps each. This scales the HSB brightness and clamps that at 1: the same
        result while the brightest channel times f stays within 255 (a channel of at most 236 for 1.08), but a brighter colour brightens
        less than in CSS (a colour already at brightness 1 not at all). Derived from a theme colour
        at paint time, never stored. */
    inline juce::Colour frameBrightened (juce::Colour c, float f)  { return c.withMultipliedBrightness (f); }

    /** The legend and tooltip swatch width: a plain square, or a line with the series marker (high contrast). */
    inline float frameSwatchWidth (bool plain)  { return plain ? frameSwatch : frameMarkedSwatch; }

    inline juce::Font frameBodyFont()
    {
        return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultSansSerifFontName()).withPointHeight (16.0f));
    }

    /** The row legend's text: the name, then the entry's value when it has one (DefaultLegend.tsx:124-133, a percentage or "No data"). */
    inline juce::String frameRowText (const LegendEntry& e)  { return e.value.isEmpty() ? e.name : e.name + "  " + e.value; }

    inline float frameTextWidth (const juce::Font& f, const juce::String& s)  { return juce::GlyphArrangement::getStringWidth (f, s); }

    /** A marker as a fillable path: filled shapes, and the cross and plus as two bars. */
    inline juce::Path frameMarkerPath (theme::MarkerShape shape, juce::Point<float> c, float r)
    {
        juce::Path p;
        const auto bar = std::max (1.0f, r * 0.5f);

        switch (shape)
        {
            case theme::MarkerShape::square:
                p.addRectangle (c.x - r * 0.85f, c.y - r * 0.85f, r * 1.7f, r * 1.7f);
                break;
            case theme::MarkerShape::triangle:
                p.addTriangle (c.x, c.y - r, c.x + r, c.y + r * 0.8f, c.x - r, c.y + r * 0.8f);
                break;
            case theme::MarkerShape::diamond:
                p.startNewSubPath (c.x, c.y - r);
                p.lineTo (c.x + r, c.y);
                p.lineTo (c.x, c.y + r);
                p.lineTo (c.x - r, c.y);
                p.closeSubPath();
                break;
            case theme::MarkerShape::cross:
                p.addLineSegment ({ c.x - r, c.y - r, c.x + r, c.y + r }, bar);
                p.addLineSegment ({ c.x + r, c.y - r, c.x - r, c.y + r }, bar);
                break;
            case theme::MarkerShape::plus:
                p.addLineSegment ({ c.x - r, c.y, c.x + r, c.y }, bar);
                p.addLineSegment ({ c.x, c.y - r, c.x, c.y + r }, bar);
                break;
            case theme::MarkerShape::circle:
                p.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
                break;
        }

        return p;
    }

    /** A path stroked in `dash` (empty: solid). PathStrokeType::createDashedStroke, juce_PathStrokeType.h:145. */
    inline juce::Path frameStroked (const juce::Path& src, const std::vector<float>& dash, float thickness)
    {
        juce::Path out;

        if (dash.empty())
            juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (out, src);
        else
            juce::PathStrokeType (thickness, juce::PathStrokeType::mitered, juce::PathStrokeType::butt)
                .createDashedStroke (out, src, dash.data(), (int) dash.size());

        return out;
    }

    inline int framePaletteSlot (int index, int count)
    {
        const auto indices = paletteIndices (std::max (count, 1));
        return index >= 0 && index < (int) indices.size() ? indices[(size_t) index] : ((index % 11) + 11) % 11;
    }
}
