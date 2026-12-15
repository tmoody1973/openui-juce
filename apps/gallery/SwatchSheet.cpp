#include "SwatchSheet.h"

namespace openui::gallery
{
    namespace
    {
        constexpr int sheetPad = 12, sheetColumnGap = 12, cellWidth = 160, cellHeight = 50, cellGap = 8, columnPad = 10;
        constexpr int chipSize = 36, titleHeight = 28, groupHeaderHeight = 20, groupGap = 8;
        constexpr int cellsPerRow = 2;
        constexpr int columnWidth = columnPad * 2 + cellsPerRow * cellWidth + (cellsPerRow - 1) * cellGap;
        constexpr float markWidth = 2.0f, markerSize = 9.0f;

        const std::array<theme::Theme, 3> sheetThemes { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };

        const char* themeTitle (theme::Theme t)
        {
            return t == theme::Theme::light ? "Light" : t == theme::Theme::dark ? "Dark" : "High contrast";
        }

        const char* markerName (theme::MarkerShape m)
        {
            switch (m)
            {
                case theme::MarkerShape::circle:    return "circle";
                case theme::MarkerShape::square:    return "square";
                case theme::MarkerShape::triangle:  return "triangle";
                case theme::MarkerShape::diamond:   return "diamond";
                case theme::MarkerShape::cross:     return "cross";
                case theme::MarkerShape::plus:      return "plus";
            }

            return "";
        }

        /** WCAG 2 contrast ratio of `fg` (alpha respected) drawn over the opaque `bg`. Mirrors `fmContrast` and `fmLuminance` in
            tests/render_tests/FormTestHarness.h, which the contrast tests use; kept local because that one lives in the test target. */
        double contrastRatio (juce::Colour fg, juce::Colour bg)
        {
            const auto lin = [] (float v) { return v <= 0.03928f ? (double) v / 12.92 : std::pow (((double) v + 0.055) / 1.055, 2.4); };
            const auto luminance = [&] (juce::Colour c) { return 0.2126 * lin (c.getFloatRed()) + 0.7152 * lin (c.getFloatGreen()) + 0.0722 * lin (c.getFloatBlue()); };
            const auto a = luminance (bg.overlaidWith (fg)), b = luminance (bg);
            return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
        }

        juce::String hexOf (juce::Colour c)
        {
            return "#" + c.toDisplayString (c.getAlpha() != 0xff).toUpperCase();
        }

        juce::String dashText (const std::vector<float>& dash)
        {
            if (dash.empty())
                return "solid";

            juce::StringArray parts;

            for (const auto d : dash)
                parts.add (juce::String (d, 0));

            return "dash " + parts.joinIntoString (" ");
        }

        /** The marker at `centre`: filled shapes for circle, square, triangle and diamond; strokes for cross and plus. */
        void drawMarker (juce::Graphics& g, theme::MarkerShape shape, juce::Point<float> centre, float size)
        {
            const auto h = size * 0.5f;
            const auto x = centre.x, y = centre.y;
            juce::Path p;

            switch (shape)
            {
                case theme::MarkerShape::circle:    p.addEllipse (x - h, y - h, size, size); break;
                case theme::MarkerShape::square:    p.addRectangle (x - h, y - h, size, size); break;
                case theme::MarkerShape::triangle:  p.addTriangle (x, y - h, x + h, y + h, x - h, y + h); break;
                case theme::MarkerShape::diamond:   p.addQuadrilateral (x, y - h, x + h, y, x, y + h, x - h, y); break;
                case theme::MarkerShape::cross:     g.drawLine (x - h, y - h, x + h, y + h, markWidth); g.drawLine (x - h, y + h, x + h, y - h, markWidth); return;
                case theme::MarkerShape::plus:      g.drawLine (x - h, y, x + h, y, markWidth); g.drawLine (x, y - h, x, y + h, markWidth); return;
            }

            g.fillPath (p);
        }
    }

    SwatchSheet::SwatchSheet()
    {
        for (size_t i = 0; i < sheetThemes.size(); ++i)
            build ((int) i, sheetThemes[i]);

        for (const auto& c : columns)
            if (! c.placed.empty())
            {
                const auto& last = c.placed.back().cell;
                columnHeight = std::max (columnHeight, last.getBottom() + columnPad);
            }

        setSize (sheetPad * 2 + 3 * columnWidth + 2 * sheetColumnGap, sheetPad * 2 + columnHeight);
    }

    void SwatchSheet::build (int index, theme::Theme th)
    {
        const auto& t = theme::tokensFor (th);
        auto& column = columns[(size_t) index];
        int y = columnPad;
        column.headers.push_back ({ { columnPad, y, columnWidth - 2 * columnPad, titleHeight }, themeTitle (th) });
        y += titleHeight;

        // A section: a header, then its swatches two to a row.
        const auto section = [&] (const juce::String& title, const std::vector<Swatch>& swatches)
        {
            column.headers.push_back ({ { columnPad, y, columnWidth - 2 * columnPad, groupHeaderHeight }, title + " (" + juce::String ((int) swatches.size()) + ")" });
            y += groupHeaderHeight;

            for (size_t i = 0; i < swatches.size(); ++i)
            {
                const auto col = (int) i % cellsPerRow, row = (int) i / cellsPerRow;
                column.placed.push_back ({ { columnPad + col * (cellWidth + cellGap), y + row * (cellHeight + cellGap), cellWidth, cellHeight },
                                           (int) column.swatches.size() });
                column.swatches.push_back (swatches[i]);
            }

            y += ((int) swatches.size() + cellsPerRow - 1) / cellsPerRow * (cellHeight + cellGap) + groupGap;
        };

        const auto make = [] (const juce::String& group, const juce::String& name, juce::Colour colour,
                              juce::Colour fg, juce::Colour bg, const juce::String& pair, const juce::String& note = {})
        {
            Swatch s;
            s.group = group;
            s.name = name;
            s.note = note;
            s.colour = colour;
            s.hasRatio = pair.isNotEmpty();
            s.ratio = s.hasRatio ? contrastRatio (fg, bg) : 0.0;
            s.pair = pair;
            return s;
        };
        const auto onPanel = [&] (const juce::String& group, const juce::String& name, juce::Colour c, const juce::String& note = {})
        {
            return make (group, name, c, c, t.panel, "vs panel", note);
        };

        std::vector<Swatch> chart, devices, roles, surfaces, marks;

        for (size_t i = 0; i < t.chart.size(); ++i)
            chart.push_back (onPanel ("Chart palette", "chart[" + juce::String ((int) i) + "]", t.chart[i]));

        devices = { onPanel ("Device kinds", "devicePads", t.devicePads, "drum pads"), onPanel ("Device kinds", "deviceSynth", t.deviceSynth, "synth"),
                    onPanel ("Device kinds", "deviceEffect", t.deviceEffect, "effect"), onPanel ("Device kinds", "deviceMaster", t.deviceMaster, "master") };

        roles = { onPanel ("Role tones", "success", t.success.accent), onPanel ("Role tones", "danger", t.danger.accent),
                  onPanel ("Role tones", "warning", t.warning.accent), onPanel ("Role tones", "info", t.info.accent),
                  onPanel ("Role tones", "link", t.link), onPanel ("Role tones", "selection", t.selection),
                  onPanel ("Role tones", "focus", t.focus), onPanel ("Role tones", "primary", t.primary) };

        const juce::String g = "Surfaces and inks";
        surfaces = { make (g, "ground", t.ground, t.ink, t.ground, "ink on it"), make (g, "panel", t.panel, t.ink, t.panel, "ink on it"),
                     make (g, "field", t.field, t.ink, t.field, "ink on it"),
                     onPanel (g, "hairline", t.hairline), onPanel (g, "border", t.border), onPanel (g, "dashedOutline", t.dashedOutline),
                     onPanel (g, "ink", t.ink), onPanel (g, "secondaryInk", t.secondaryInk), onPanel (g, "muted", t.muted), onPanel (g, "hint", t.hint),
                     make (g, "key", t.key, t.keyInk, t.key, "keyInk on it"), make (g, "keyInk", t.keyInk, t.keyInk, t.key, "vs key"),
                     make (g, "keyMuted", t.keyMuted, t.keyMuted, t.key, "vs key"), make (g, "functionKey", t.functionKey, t.ink, t.functionKey, "ink on it"),
                     make (g, "display", t.display, t.displayInk, t.display, "displayInk on it"), make (g, "displayInk", t.displayInk, t.displayInk, t.display, "vs display"),
                     make (g, "displayDim", t.displayDim, t.displayDim, t.display, "vs display"), make (g, "segOff", t.segOff, {}, {}, {}),
                     onPanel (g, "accent", t.accent), onPanel (g, "meter", t.meter) };

        // Series marks are for high contrast, where a colour never carries a series alone.
        if (th == theme::Theme::highContrast)
            for (size_t i = 0; i < t.seriesMarks.size(); ++i)
            {
                auto s = make ("Series marks", "seriesMarks[" + juce::String ((int) i) + "]", t.chart[i], {}, {}, {},
                               dashText (t.seriesMarks[i].dash) + ", " + markerName (t.seriesMarks[i].marker));
                s.markIndex = (int) i;
                marks.push_back (std::move (s));
            }

        section ("Chart palette", chart);
        section ("Device kinds", devices);
        section ("Role tones", roles);
        section ("Surfaces and inks", surfaces);

        if (! marks.empty())
            section ("Series marks: dash and marker", marks);
    }

    const std::vector<SwatchSheet::Swatch>& SwatchSheet::swatches (theme::Theme t) const
    {
        return columns[(size_t) (t == theme::Theme::light ? 0 : t == theme::Theme::dark ? 1 : 2)].swatches;
    }

    int SwatchSheet::swatchCount (theme::Theme t) const  { return (int) swatches (t).size(); }

    int SwatchSheet::swatchCount() const
    {
        int total = 0;

        for (const auto& c : columns)
            total += (int) c.swatches.size();

        return total;
    }

    juce::Rectangle<int> SwatchSheet::columnBounds (int index) const
    {
        return { sheetPad + index * (columnWidth + sheetColumnGap), sheetPad, columnWidth, columnHeight };
    }

    void SwatchSheet::paint (juce::Graphics& g)
    {
        for (size_t i = 0; i < sheetThemes.size(); ++i)
            paintColumn (g, (int) i, sheetThemes[i]);
    }

    void SwatchSheet::paintColumn (juce::Graphics& g, int index, theme::Theme th) const
    {
        const auto& t = theme::tokensFor (th);
        const auto& column = columns[(size_t) index];
        const auto bounds = columnBounds (index);
        const auto origin = bounds.getPosition();

        g.setColour (t.panel);
        g.fillRect (bounds);
        g.setColour (t.border);
        g.drawRect (bounds, 1);

        for (size_t h = 0; h < column.headers.size(); ++h)
        {
            g.setColour (h == 0 ? t.ink : t.secondaryInk);
            g.setFont (juce::FontOptions (h == 0 ? 15.0f : 10.0f));
            g.drawText (h == 0 ? column.headers[h].text : column.headers[h].text.toUpperCase(), column.headers[h].area.translated (origin.x, origin.y),
                        juce::Justification::centredLeft, true);
        }

        for (const auto& p : column.placed)
        {
            const auto& s = column.swatches[(size_t) p.swatch];
            const auto cell = p.cell.translated (origin.x, origin.y);
            const auto chip = juce::Rectangle<int> (cell.getX(), cell.getCentreY() - chipSize / 2, chipSize, chipSize);

            if (s.markIndex >= 0)
            {
                // A sample series: the dash, and the marker at its middle, in the series colour.
                const auto& mark = t.seriesMarks[(size_t) s.markIndex];
                const auto y = (float) chip.getCentreY();
                juce::Path line;
                line.startNewSubPath ((float) chip.getX(), y);
                line.lineTo ((float) chip.getRight(), y);
                g.setColour (s.colour);

                if (mark.dash.empty())
                    g.strokePath (line, juce::PathStrokeType (markWidth));
                else
                {
                    juce::Path dashed;
                    juce::PathStrokeType (markWidth).createDashedStroke (dashed, line, mark.dash.data(), (int) mark.dash.size());
                    g.fillPath (dashed);
                }

                drawMarker (g, mark.marker, { (float) chip.getCentreX(), y }, markerSize);
            }
            else
            {
                g.setColour (s.colour);
                g.fillRect (chip);
                g.setColour (t.muted);
                g.drawRect (chip, 1);
            }

            const auto text = cell.withTrimmedLeft (chipSize + 6);
            g.setColour (t.ink);
            g.setFont (juce::FontOptions (10.5f));
            g.drawText (s.markIndex >= 0 ? s.name : s.note.isEmpty() ? s.name : s.name + " (" + s.note + ")", text.withHeight (cell.getHeight() / 3),
                        juce::Justification::centredLeft, true);

            g.setColour (t.secondaryInk);
            g.setFont (juce::FontOptions (9.5f));
            g.drawText (s.markIndex >= 0 ? s.note : hexOf (s.colour), text.withHeight (cell.getHeight() / 3).translated (0, cell.getHeight() / 3),
                        juce::Justification::centredLeft, true);

            if (s.hasRatio)
                g.drawText (juce::String (s.ratio, 2) + ":1 " + s.pair, text.withHeight (cell.getHeight() / 3).translated (0, 2 * (cell.getHeight() / 3)),
                            juce::Justification::centredLeft, true);
            else if (s.markIndex >= 0)
                g.drawText (hexOf (s.colour), text.withHeight (cell.getHeight() / 3).translated (0, 2 * (cell.getHeight() / 3)),
                            juce::Justification::centredLeft, true);
        }
    }
}
