#include "Theme.h"

// The three token sets. Light and the dark surfaces and inks are the mockups' (cited per line); every value marked
// "proposed" is ours and waits for Tarik's approval on the swatch sheet (docs/plans/m5-rulings.md Ruling 1).

namespace openui::theme
{
    namespace
    {
        juce::Colour thc (juce::uint32 argb)  { return juce::Colour (argb); }

        /** Corners and type: the light mockups', the same in every theme (Tarik, December 13). */
        void thShape (Tokens& t)
        {
            t.radiusSmall = 2.0f;    // keys and buttons
            t.radiusMedium = 3.0f;   // fields, displays and rows
            t.radiusLarge = 4.0f;    // cards
            t.focusWidth = 2.0f;
            t.shadowScale = 1.0f;

            //            size  weight tracking upper  mono   lineHeight
            t.type.body  = { 14.0f, 400,  0.0f,  false, false, 1.2f };    // body 14 px
            t.type.label = { 13.0f, 500,  0.0f,  false, false, 1.2f };    // .pl, .row
            t.type.tiny  = { 9.5f,  600,  1.1f,  true,  false, 1.2f };    // .tiny
            t.type.tag   = { 9.0f,  700,  1.0f,  true,  false, 1.2f };    // .tag
            t.type.key   = { 12.0f, 600,  0.0f,  false, false, 1.2f };    // .k, .kk
            t.type.value = { 11.0f, 400,  0.0f,  false, true,  1.2f };    // .val, .n
            t.type.step  = { 12.5f, 400,  0.0f,  false, false, 1.45f };   // step text
            t.type.mark  = { 16.0f, 700, -0.2f,  false, false, 1.2f };    // .mark

            for (auto& m : t.seriesMarks)
                m = { {}, MarkerShape::circle };   // solid lines and round dots, as the reference
        }

        /** Code keeps today's colours (TextBlocks.cpp), drawn on `display`, which is near black in light and dark alike. */
        void thCodeOnDisplay (Tokens& t)
        {
            t.codePlain = thc (0xffd4d4d4);
            t.codeKeyword = thc (0xff569cd6);
            t.codeString = thc (0xffce9178);
            t.codeComment = thc (0xff6a9955);
            t.codeNumber = thc (0xffb5cea8);
            t.codeHighlight = thc (0xff264f78);
        }

        Tokens thLight()
        {
            Tokens t {};
            thShape (t);
            thCodeOnDisplay (t);

            // docs/mockups/light/*.html :root
            t.ground = thc (0xffe8e4dc);  t.panel = thc (0xfff4f1eb);  t.field = thc (0xfffbfaf7);
            t.hairline = thc (0xffcbc5ba);  t.dashedOutline = thc (0xffa8a196);
            t.ink = thc (0xff1d1e20);  t.muted = thc (0xff5a564f);  t.hint = thc (0xff6a665e);
            t.key = thc (0xff2c2e31);  t.keyInk = thc (0xfff3efe8);  t.keyMuted = thc (0xffb8b2a8);  t.functionKey = thc (0xffd8d3c9);
            t.display = thc (0xff0f1011);  t.displayInk = thc (0xfff3efe8);  t.displayDim = thc (0xff9a958c);  t.segOff = thc (0xff232528);
            t.accent = thc (0xffff7a45);  t.meter = thc (0xff3ed6b5);
            t.border = t.hairline;      // the light mockups outline cards and rows with --hair
            t.secondaryInk = t.muted;   // the light mockups' secondary text is --muted

            // proposed
            t.neutral  = { thc (0xff5a564f), thc (0xffe8e4dc), thc (0xff1d1e20) };
            t.info     = { thc (0xff2f5d8a), thc (0xffe3eaf2), thc (0xff1f4a73) };
            t.success  = { thc (0xff2f7a3a), thc (0xffe2efe3), thc (0xff1f5a28) };
            t.warning  = { thc (0xffb07a10), thc (0xfff5ecd6), thc (0xff6b4a08) };
            t.danger   = { thc (0xffb3261e), thc (0xfff6e1de), thc (0xff8e1f18) };
            t.inverted = { thc (0xfff3efe8), thc (0xff1d1e20), thc (0xfff3efe8) };
            t.link = thc (0xff1f4e8c);  t.selection = thc (0xff3a3d42);  t.focus = thc (0xff2f5d8a);
            t.primary = thc (0xff2c2e31);  t.onPrimary = thc (0xfff3efe8);
            t.chart = { thc (0xff2f5d8a), thc (0xff1f7a6e), thc (0xff7a3e8e), thc (0xffa8432f), thc (0xff5e6b1f), thc (0xff4a5560),
                        thc (0xffa33a6b), thc (0xff8a6212), thc (0xff4b4fa6), thc (0xff2f7a3a), thc (0xff7a4a2a) };
            t.devicePads = thc (0xff4a6a8a);  t.deviceSynth = thc (0xff6e5ba8);  t.deviceEffect = thc (0xff2f7a6e);  t.deviceMaster = thc (0xff1d1e20);
            return t;
        }

        Tokens thDark()
        {
            Tokens t {};
            thShape (t);
            t.dark = true;
            thCodeOnDisplay (t);

            // docs/mockups/*.html (charcoal)
            t.ground = thc (0xff121314);  t.panel = thc (0xff1b1d1f);  t.ink = thc (0xfff3efe8);
            t.hairline = thc (0xff2a2d30);  t.border = thc (0xff34383c);  t.dashedOutline = thc (0xff34383c);   // its 1.5px dashed border
            t.muted = thc (0xff9ba1a6);  t.secondaryInk = thc (0xffb4babf);
            t.key = thc (0xff24272a);  t.keyInk = thc (0xfff3efe8);   // the pads
            t.segOff = thc (0xff2e3236);                                // the unlit step cells
            t.accent = thc (0xffff7a45);  t.meter = thc (0xff3ed6b5);

            // proposed: roles the charcoal mockups do not show
            t.field = thc (0xff24272a);  t.hint = t.muted;  t.keyMuted = t.muted;  t.functionKey = thc (0xff2e3236);
            t.display = thc (0xff0f1011);  t.displayInk = thc (0xfff3efe8);  t.displayDim = thc (0xff9a958c);
            t.neutral  = { thc (0xff9ba1a6), thc (0xff24272a), thc (0xfff3efe8) };
            t.info     = { thc (0xff6fa3d6), thc (0xff1e2a36), thc (0xffa9c8e8) };
            t.success  = { thc (0xff6fc27e), thc (0xff1e2e22), thc (0xffa6ddb0) };
            t.warning  = { thc (0xffd6a94a), thc (0xff33291a), thc (0xffe8c98a) };
            t.danger   = { thc (0xffe07068), thc (0xff3a1f1d), thc (0xfff0a8a2) };
            t.inverted = { thc (0xff1d1e20), thc (0xfff3efe8), thc (0xff1d1e20) };
            t.link = thc (0xff8fb4f0);  t.selection = thc (0xffc9ced3);  t.focus = thc (0xff8fb4f0);
            t.primary = thc (0xfff3efe8);  t.onPrimary = thc (0xff121314);
            t.chart = { thc (0xff6fa3d6), thc (0xff4fc2b0), thc (0xffb98ad0), thc (0xffe08a72), thc (0xffa9b85a), thc (0xff9aa6b2),
                        thc (0xffe07ba8), thc (0xffd6a94a), thc (0xff8f93e8), thc (0xff6fc27e), thc (0xffc4926a) };
            t.devicePads = thc (0xff7fa3c8);  t.deviceSynth = thc (0xffa897e0);  t.deviceEffect = thc (0xff4fc2b0);  t.deviceMaster = thc (0xffd8d4cc);
            return t;
        }

        /** Proposed in full (design 8 item 0): black on white, every outline dark enough for 4.5:1, every series its own mark. */
        Tokens thHighContrast()
        {
            Tokens t {};
            thShape (t);
            t.highContrast = true;
            t.shadowScale = 0.0f;   // high contrast draws no shadows

            t.ground = thc (0xfff0f0f0);  t.panel = thc (0xffffffff);  t.field = thc (0xffffffff);
            t.hairline = thc (0xff595959);  t.border = thc (0xff3d3d3d);  t.dashedOutline = thc (0xff595959);
            t.ink = thc (0xff000000);  t.secondaryInk = thc (0xff1f1f1f);  t.muted = thc (0xff2e2e2e);  t.hint = thc (0xff3d3d3d);
            t.key = thc (0xff000000);  t.keyInk = thc (0xffffffff);  t.keyMuted = thc (0xffd0d0d0);  t.functionKey = thc (0xffd9d9d9);
            t.display = thc (0xff000000);  t.displayInk = thc (0xffffffff);  t.displayDim = thc (0xffc8c8c8);  t.segOff = thc (0xff262626);
            t.accent = thc (0xffc2410c);  t.meter = thc (0xff00715a);

            t.neutral  = { thc (0xff3d3d3d), thc (0xfff0f0f0), thc (0xff000000) };
            t.info     = { thc (0xff003a8c), thc (0xffe8f0fd), thc (0xff002d6e) };
            t.success  = { thc (0xff005a1e), thc (0xffe6f4ea), thc (0xff004717) };
            t.warning  = { thc (0xff6b4100), thc (0xfffff4db), thc (0xff5a3700) };
            t.danger   = { thc (0xff9e0000), thc (0xfffdecec), thc (0xff8a0000) };
            t.inverted = { thc (0xffffffff), thc (0xff000000), thc (0xffffffff) };
            t.link = thc (0xff0033cc);  t.selection = thc (0xff000000);  t.focus = thc (0xff0033cc);
            t.primary = thc (0xff000000);  t.onPrimary = thc (0xffffffff);

            t.codePlain = thc (0xffffffff);  t.codeKeyword = thc (0xff7cc4ff);  t.codeString = thc (0xffffb38a);
            t.codeComment = thc (0xff8fc27a);  t.codeNumber = thc (0xffc8e6b0);
            t.codeHighlight = thc (0xff0d2740);   // selected code is drawn on it: every code colour at least 7:1 (worst, comment, 7.36:1)

            t.chart = { thc (0xff1f4a73), thc (0xff0f5f55), thc (0xff5e2a70), thc (0xff8a3220), thc (0xff4a5512), thc (0xff3a434c),
                        thc (0xff85284f), thc (0xff6e4c00), thc (0xff3a3e8c), thc (0xff1f5f2a), thc (0xff5e3518) };
            t.devicePads = thc (0xff1f4a73);  t.deviceSynth = thc (0xff5e2a70);  t.deviceEffect = thc (0xff0f5f55);  t.deviceMaster = thc (0xff000000);

            // 6 markers by 4 dash patterns: series i takes marker i % 6 and dash i % 4, distinct for the first 12.
            const std::array<MarkerShape, 6> markers { MarkerShape::circle, MarkerShape::square, MarkerShape::triangle,
                                                       MarkerShape::diamond, MarkerShape::cross, MarkerShape::plus };
            const std::array<std::vector<float>, 4> dashes { std::vector<float> {}, std::vector<float> { 6.0f, 3.0f },
                                                             std::vector<float> { 2.0f, 2.0f }, std::vector<float> { 8.0f, 3.0f, 2.0f, 3.0f } };

            for (size_t i = 0; i < t.seriesMarks.size(); ++i)
                t.seriesMarks[i] = { dashes[i % dashes.size()], markers[i % markers.size()] };

            return t;
        }

        int thLiveLooks = 0;
    }

    juce::String folderName (Theme t)
    {
        switch (t)
        {
            case Theme::dark:          return "dark";
            case Theme::highContrast:  return "contrast";
            case Theme::light:         break;
        }

        return "light";
    }

    const Tokens& tokensFor (Theme t)
    {
        static const Tokens light = thLight(), dark = thDark(), contrast = thHighContrast();

        switch (t)
        {
            case Theme::dark:          return dark;
            case Theme::highContrast:  return contrast;
            case Theme::light:         break;
        }

        return light;
    }

    OpenUILookAndFeel::OpenUILookAndFeel (Theme t) : which (t)
    {
        const auto& k = tokens();
        using UI = juce::LookAndFeel_V4::ColourScheme::UIColour;
        juce::LookAndFeel_V4::ColourScheme scheme = getLightColourScheme();
        scheme.setUIColour (UI::windowBackground, k.panel);
        scheme.setUIColour (UI::widgetBackground, k.field);
        scheme.setUIColour (UI::menuBackground, k.field);
        scheme.setUIColour (UI::outline, k.border);
        scheme.setUIColour (UI::defaultText, k.ink);
        scheme.setUIColour (UI::defaultFill, k.muted);
        scheme.setUIColour (UI::highlightedText, k.onPrimary);
        scheme.setUIColour (UI::highlightedFill, k.primary);   // a primary Button's fill, a selected pill, a slider's track
        scheme.setUIColour (UI::menuText, k.ink);
        setColourScheme (scheme);

        setColour (juce::TextEditor::focusedOutlineColourId, k.focus);   // the scheme gives the plain outline
        ++thLiveLooks;
    }

    OpenUILookAndFeel::~OpenUILookAndFeel()
    {
        --thLiveLooks;
    }

    int OpenUILookAndFeel::liveCount() noexcept
    {
        return thLiveLooks;
    }

    juce::PopupMenu::Options OpenUILookAndFeel::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
    {
        return juce::LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label).withParentComponent (box.getTopLevelComponent());
    }

    namespace
    {
        /** The OpenUILookAndFeel in force for `c`: its own, else its nearest ancestor's. A child that holds a private look (a
            choice group's toggle buttons) has none of its own, and still belongs to the theme of the Panel it sits in. */
        const OpenUILookAndFeel* themedLookOf (const juce::Component& c)
        {
            for (const auto* p = &c; p != nullptr; p = p->getParentComponent())
                if (const auto* look = dynamic_cast<const OpenUILookAndFeel*> (&p->getLookAndFeel()))
                    return look;

            return nullptr;
        }
    }

    const Tokens& themeOf (const juce::Component& c)
    {
        if (const auto* look = themedLookOf (c))
            return look->tokens();

        return tokensFor (Theme::light);
    }

    juce::Colour secondaryInkOf (const juce::Component& c)
    {
        if (const auto* look = themedLookOf (c))
            return look->tokens().secondaryInk;

        return c.getLookAndFeel().findColour (juce::Label::textColourId).withMultipliedAlpha (0.6f);
    }

    juce::Colour hintInkOf (const juce::Component& c)
    {
        if (const auto* look = themedLookOf (c))
            return look->tokens().hint;

        return c.getLookAndFeel().findColour (juce::TextEditor::textColourId).withAlpha (0.5f);
    }
}
