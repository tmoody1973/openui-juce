#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

/** The theme (design 6.2, MOO-948): one LookAndFeel and three token sets.

    Light is the default (decision 008), from the `:root` of the light mockups (`docs/mockups/light/`). Dark is the
    charcoal mockups' (the `.html` files in `docs/mockups/`). High contrast is for people with low vision (design 8 item 0):
    text and icons at least 7:1, outlines and the focus ring at least 4.5:1, a focus ring of at least 2 px, and nothing shown
    by colour alone.
    All three share the light corners and the light type. Values marked proposed in `docs/plans/m5-rulings.md` Ruling 1
    wait for Tarik's approval on the swatch sheet.

    The rule for every component: read tokens in `paint()` through `themeOf (*this)`, or re-derive them in
    `lookAndFeelChanged` and `parentHierarchyChanged` (as ToneLabel.h does). Never cache a colour from `update()`. A component
    that caches anything built from tokens (a text layout, a path, a gradient, a font) drops it in `lookAndFeelChanged`. */
namespace openui::theme
{
    /** The three looks a Panel can switch between at run time (Panel::setTheme). */
    enum class Theme { light, dark, highContrast };

    /** The folder a theme's snapshots and contact sheet live in: "light", "dark", "contrast". */
    juce::String folderName (Theme);

    /** A semantic colour: `accent` for a mark or an icon, `fill` for the ground it tints, `ink` for text on that fill. */
    struct Tone { juce::Colour accent, fill, ink; };

    /** A type style. `size` in px; `weight` as CSS (400 regular, 600 semibold, 700 bold); `tracking` in px;
        `upper` for small uppercase labels; `mono` for the monospace face; `lineHeight` as a multiple of the size. */
    struct TypeRole
    {
        float size;
        int weight;
        float tracking;
        bool upper;
        bool mono;
        float lineHeight;
    };

    enum class MarkerShape { circle, square, triangle, diamond, cross, plus };

    /** How a chart series is drawn apart from its colour: `dash` as `Path` dash lengths (empty for a solid line), and the
        marker at each point. Every chart draws these on one code path, so high contrast needs no branch. */
    struct SeriesMark
    {
        std::vector<float> dash;
        MarkerShape marker;
    };

    /** One theme's design tokens: every colour, corner radius and type style the renderer paints with. A component of
        your own reads them through `themeOf (*this)` in paint(), so it follows the Panel's theme. */
    struct Tokens
    {
        // Surfaces and inks (Global Constraints). `border` is a card or control outline; `secondaryInk` is text one step
        // below `ink`; `hint` the faintest text. The `key`, `display` and `seg` colours are the hardware ones.
        juce::Colour ground, panel, field, hairline, border, dashedOutline;
        juce::Colour ink, secondaryInk, muted, hint;
        juce::Colour key, keyInk, keyMuted, functionKey;
        juce::Colour display, displayInk, displayDim, segOff;
        juce::Colour accent, meter;   // accent: whatever is live or just changed (decision 008); meter: meters and waveforms

        // Roles the approved palette does not define (design 6.2, proposed).
        Tone neutral, info, success, warning, danger, inverted;
        juce::Colour link, selection, focus, primary, onPrimary;

        // Code, drawn on `display` (proposed).
        juce::Colour codePlain, codeKeyword, codeString, codeComment, codeNumber, codeHighlight;

        std::array<juce::Colour, 11> chart;   // ordered series colours (proposed, design 8.2)
        juce::Colour devicePads, deviceSynth, deviceEffect, deviceMaster;   // decision 014 (proposed, design 8.3)

        float radiusSmall, radiusMedium, radiusLarge;   // 2 px keys and buttons, 3 px fields, displays and rows, 4 px cards
        float focusWidth;                               // at least 2 in high contrast
        bool dark = false;                                     // the dark set of the reference's tokens (shadows, the card overlay); read this, not a theme name
        float shadowScale = 1.0f;                              // multiplies every resting shadow alpha (components/RestingShadow.h): 1, or 0 for none
        bool highContrast = false;                             // the high-contrast set: soft looks (a faded title over a picture) go full strength
        std::array<SeriesMark, 11> seriesMarks;

        /** In their own struct because `key` is also the key colour above: `tokens.type.key` is the key label style. */
        struct Type { TypeRole body, label, tiny, tag, key, value, step, mark; } type;
    };

    /** A theme's tokens. A static set: safe to keep the reference, from any thread. */
    const Tokens& tokensFor (Theme);

    /** The one look (design 6.2). It sets the LookAndFeel_V4 colour scheme and the colour IDs components read through
        `findColour` from the tokens, and keeps every ComboBox pop-up inside the window. */
    class OpenUILookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        explicit OpenUILookAndFeel (Theme);
        ~OpenUILookAndFeel() override;

        Theme theme() const noexcept                 { return which; }
        const Tokens& tokens() const noexcept        { return tokensFor (which); }

        /** Pop-ups that stay inside the window: JUCE builds a ComboBox's menu without a parent, which makes it a separate
            OS window (plugin hosts handle those badly). This parents it to the top-level component the ComboBox sits in.
            A host that replaces the Panel's look must override this the same way, or every Select pops up in its own window. */
        juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;

        /** Constructed minus destroyed, for the growth test (Task 0.3). Message thread only. */
        static int liveCount() noexcept;

    private:
        Theme which;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OpenUILookAndFeel)
    };

    /** The tokens of the OpenUILookAndFeel in force for `c` (its own or its nearest ancestor's), else the light ones.
        A child that holds a private look (the choice groups' toggle buttons) gets its tokens from its nearest themed ancestor,
        so it may call this and the two helpers below from its look's paint code. Never cache what they return: call them in
        paint(), so a Panel::setTheme reaches every component without one being rebuilt. */
    const Tokens& themeOf (const juce::Component& c);

    /** Text one step below `ink` (a subtitle, a description, a table header): the `secondaryInk` token under an OpenUILookAndFeel,
        and under a host look the look's own text colour at the reference's 60%, so a host look still decides the colour. */
    juce::Colour secondaryInkOf (const juce::Component& c);

    /** The faintest text (a placeholder): the `hint` token under an OpenUILookAndFeel, else the look's text colour at 50%. */
    juce::Colour hintInkOf (const juce::Component& c);
}
