#include "SignalPathPanel.h"

#include <algorithm>
#include <map>

namespace sixteen
{
    namespace
    {
        bool isDevice (const RackDevice& d)  { return d.active && d.kind != "master"; }

        /** The engine's name for a device's output, as `heard` spells it. */
        juce::String tokenOf (const RackDevice& d)
        {
            return d.kind == "pads" ? juce::String ("Pads") : (d.kind == "synth" ? "Synth " : "Fx ") + juce::String (d.slot);
        }

        juce::String keyOf (const RackDevice& d)
        {
            const auto name = d.kind == "pads" ? juce::String ("Pads") : d.kind == "synth" ? juce::String ("Synth")
                            : d.type.isNotEmpty() ? d.type : juce::String ("Effect");
            return juce::String (d.position) + " " + name;
        }

        int countActive (const std::vector<RackDevice>& rack, const juce::String& kind)
        {
            return (int) std::count_if (rack.begin(), rack.end(), [&kind] (const RackDevice& d) { return d.active && d.kind == kind; });
        }

        juce::String plural (int n, const juce::String& noun)  { return juce::String (n) + " " + noun + (n == 1 ? "" : "s"); }
    }

    std::vector<std::vector<juce::String>> signalPathRows (const std::vector<RackDevice>& rack)
    {
        std::vector<const RackDevice*> on;

        for (const auto& d : rack)
            if (isDevice (d))
                on.push_back (&d);

        std::stable_sort (on.begin(), on.end(), [] (const RackDevice* a, const RackDevice* b) { return a->position < b->position; });

        std::map<juce::String, const RackDevice*> takes;   // a source's name -> the effect that hears it (the engine allows one)

        for (const auto* d : on)
            if (d->kind == "effect" && d->heard.isNotEmpty())
                takes[d->heard] = d;

        struct Head { juce::String key, token; };
        std::vector<Head> heads;

        if (takes.count ("Input") > 0)
            heads.push_back ({ "Input", "Input" });

        for (const auto* d : on)
        {
            if (d->kind != "effect" || d->heard.isEmpty())   // a source, or an effect that hears silence: still a chain into the master
                heads.push_back ({ keyOf (*d), tokenOf (*d) });

            if (d->kind == "synth" && takes.count (tokenOf (*d) + " pre-filter") > 0)
                heads.push_back ({ keyOf (*d) + " pre-filter", tokenOf (*d) + " pre-filter" });
        }

        std::vector<std::vector<juce::String>> rows;

        for (const auto& head : heads)
        {
            std::vector<juce::String> row { head.key };
            auto token = head.token;

            for (int hops = 0; hops < totalSlots && takes.count (token) > 0; ++hops)   // the engine refuses loops; the bound is a guard
            {
                const auto* next = takes[token];
                row.push_back (keyOf (*next));
                token = tokenOf (*next);
            }

            row.push_back ("Master");
            rows.push_back (std::move (row));
        }

        return rows;
    }

    int slotsInUse (const std::vector<RackDevice>& rack)
    {
        return (int) std::count_if (rack.begin(), rack.end(), isDevice);
    }

    juce::String freeSlotsText (const std::vector<RackDevice>& rack)
    {
        juce::StringArray free;

        if (countActive (rack, "pads") == 0)
            free.add ("the drum pads");

        if (const auto synths = 3 - countActive (rack, "synth"); synths > 0)
            free.add (plural (synths, "synth"));

        if (const auto effects = 8 - countActive (rack, "effect"); effects > 0)
            free.add (plural (effects, "effect"));

        if (free.isEmpty())
            return {};

        const auto lastOne = free[free.size() - 1];
        free.remove (free.size() - 1);
        return "Ask for another device: " + (free.isEmpty() ? lastOne : free.joinIntoString (", ") + " and " + lastOne) + " free.";
    }
}

namespace sixteen::ui
{
    namespace
    {
        // docs/mockups/light/4-rack.png at 1x: 14 px padding, the tiny title, 26 px keys with 10 px sides, a 24 px arrow gap,
        // wrapped lines 6 px apart and chains 10 px apart; the diagnostics in 12 px muted text under the rows.
        constexpr int pad = 14, titleLine = 14, titleGap = 8, keyHeight = 26, keySide = 10, arrowWidth = 24, arrowIcon = 12,
                      wrapGap = 6, chainGap = 10, diagnosticGap = 10;

        juce::Font keyFont()  { return font (13.0f, 600); }

        juce::TextLayout diagnosticLayout (const juce::String& text, int width, juce::Colour colour)
        {
            juce::AttributedString s;
            s.append (text, font (12.0f), colour);
            s.setLineSpacing (3.0f);
            juce::TextLayout l;
            l.createLayout (s, (float) juce::jmax (1, width));
            return l;
        }

        /** What makes a device the one that just changed: it arrived, or its source, type or bypass moved. */
        bool changed (const RackDevice& now, const RackDevice& before)
        {
            return now.active != before.active || now.heard != before.heard || now.type != before.type || now.bypass != before.bypass;
        }
    }

    juce::String SignalPathPanel::accented() const
    {
        for (const auto& d : last)
            if (d.device == accentDevice && isDevice (d))
                return keyOf (d);

        return {};
    }

    void SignalPathPanel::refresh (const std::vector<RackDevice>& rack, const juce::StringArray& lines)
    {
        auto rows = signalPathRows (rack);
        const auto litBefore = accented();

        // The first look sets the baseline and lights nothing.
        if (seenOnce && last.size() == rack.size())
            for (size_t i = 0; i < rack.size(); ++i)
                if (isDevice (rack[i]) && changed (rack[i], last[i]))
                    accentDevice = rack[i].device;

        seenOnce = true;
        last = rack;

        if (rows != shown || lines != diagnostics || accented() != litBefore)
        {
            shown = std::move (rows);
            diagnostics = lines;
            repaint();
        }
    }

    SignalPathPanel::Layout SignalPathPanel::layout (int width) const
    {
        Layout out;
        const auto inner = juce::jmax (1, width - 2 * pad);
        int y = pad + titleLine + titleGap;

        for (size_t r = 0; r < shown.size(); ++r)
        {
            if (r > 0)
                y += keyHeight + chainGap;

            int x = 0;

            for (size_t k = 0; k < shown[r].size(); ++k)
            {
                const auto w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (keyFont(), shown[r][k])) + 2 * keySide;
                const auto arrowAfter = k + 1 < shown[r].size() ? arrowWidth : 0;

                if (x > 0 && x + w + arrowAfter > inner)   // wrap a key and its arrow together: an arrow ends the line it follows, as in the mockup
                {
                    x = 0;
                    y += keyHeight + wrapGap;
                }

                Placed p { shown[r][k], { pad + x, y, w, keyHeight }, {} };
                x += w;

                if (arrowAfter > 0)
                {
                    p.arrow = { pad + x, y, arrowAfter, keyHeight };
                    x += arrowAfter;
                }

                out.keys.push_back (p);
            }
        }

        out.rowsBottom = shown.empty() ? y : y + keyHeight;
        out.diagnosticTop = out.rowsBottom + diagnosticGap;
        out.height = diagnostics.isEmpty() ? out.rowsBottom + pad
                                           : out.diagnosticTop + (int) std::ceil (diagnosticLayout (diagnosticText(), inner, {}).getHeight()) + pad;
        return out;
    }

    int SignalPathPanel::preferredHeight (int width) const  { return layout (width).height; }

    void SignalPathPanel::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);
        const auto bounds = getLocalBounds().toFloat();

        g.setColour (t.panel);
        g.fillRoundedRectangle (bounds, t.radiusLarge);
        g.setColour (t.hairline);
        g.drawRoundedRectangle (bounds.reduced (0.5f), t.radiusLarge, 1.0f);

        g.setColour (t.muted);
        g.setFont (tinyFont());
        g.drawText ("SIGNAL PATH", pad, pad, getWidth() - 2 * pad, titleLine, juce::Justification::centredLeft, false);

        const auto shape = layout (getWidth());
        const auto lit = accented();
        auto arrow = openui::render::IconSet::find ("arrow-right");

        if (arrow != nullptr)
            openui::render::IconSet::tint (*arrow, t.ink);

        for (const auto& p : shape.keys)
        {
            g.setColour (p.text == lit ? t.accent : t.functionKey);
            g.fillRoundedRectangle (p.key.toFloat(), t.radiusSmall);
            g.setColour (t.ink);
            g.setFont (keyFont());
            g.drawText (p.text, p.key, juce::Justification::centred, false);

            if (arrow != nullptr && ! p.arrow.isEmpty())
                arrow->drawWithin (g, p.arrow.toFloat().withSizeKeepingCentre ((float) arrowIcon, (float) arrowIcon), juce::RectanglePlacement::centred, 1.0f);
        }

        if (! diagnostics.isEmpty())
            diagnosticLayout (diagnosticText(), getWidth() - 2 * pad, t.muted)
                .draw (g, juce::Rectangle<int> (pad, shape.diagnosticTop, getWidth() - 2 * pad, getHeight() - shape.diagnosticTop).toFloat());
    }

    //==========================================================================
    namespace
    {
        const juce::StringArray& effectTypes()
        {
            // ponytail: the same eight as SixteenTools and the Device schema; one shared list when a ninth type exists
            static const juce::StringArray types { "EQ", "Compressor", "Delay", "Reverb", "Chorus", "Phaser", "Drive", "Limiter" };
            return types;
        }
    }

    void EmptySlot::setRack (const std::vector<RackDevice>& rack)
    {
        const auto label = "SLOT " + juce::String (slotsInUse (rack) + 1) + ", EMPTY";
        const auto text = freeSlotsText (rack);

        if (label != slotLabel || text != sentence)
        {
            slotLabel = label;
            sentence = text;
            repaint();
        }
    }

    juce::PopupMenu EmptySlot::menu() const
    {
        juce::PopupMenu m;

        for (int i = 0; i < effectTypes().size(); ++i)
            m.addItem (i + 1, effectTypes()[i]);

        m.addSeparator();
        m.addItem (effectTypes().size() + 1, juce::String (juce::CharPointer_UTF8 ("Something else\xe2\x80\xa6")));
        return m;
    }

    void EmptySlot::choose (int itemId)
    {
        if (onPrefill == nullptr || itemId < 1 || itemId > effectTypes().size() + 1)
            return;

        const auto type = effectTypes()[itemId - 1];   // empty for "Something else…" (StringArray answers an empty string past its end)
        onPrefill (type.isEmpty() ? juce::String ("Add a ") : juce::String (type == "EQ" ? "Add an " : "Add a ") + type + " for ");
    }

    void EmptySlot::mouseUp (const juce::MouseEvent& e)
    {
        if (! e.mouseWasClicked())
            return;

        juce::Component::SafePointer<EmptySlot> self (this);
        // Inside the window, as the theme does for ComboBox menus: a plugin host handles a separate menu window badly.
        menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (getTopLevelComponent()),
                              [self] (int id) { if (self != nullptr) self->choose (id); });
    }

    void EmptySlot::paint (juce::Graphics& g)
    {
        const auto& t = openui::theme::themeOf (*this);

        // As the empty panel's outline (docs/mockups/light/NOTES.md 4): 1 px dashed `dashedOutline`, radius 4.
        juce::Path outline, dashed;
        outline.addRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), t.radiusLarge);
        const float dashes[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (t.dashedOutline);
        g.fillPath (dashed);

        constexpr int gap = 12;
        const auto body = font (13.0f);
        const auto labelWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (tinyFont(), slotLabel));
        const auto textWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (body, sentence));
        auto row = getLocalBounds().reduced (12, 0).withSizeKeepingCentre (juce::jmin (getWidth() - 24, labelWidth + gap + textWidth), getHeight());

        g.setColour (t.muted);
        g.setFont (tinyFont());
        g.drawText (slotLabel, row.removeFromLeft (labelWidth), juce::Justification::centredLeft, false);
        row.removeFromLeft (gap);
        g.setFont (body);
        g.drawText (sentence, row, juce::Justification::centredLeft, true);
    }
}
