#pragma once

#include "../Standard.h"
#include "MdLayout.h"

#include <functional>
#include <optional>

// Markdown inside the existing text components (Milestone 5, Task 2.4, MOO-950). InlineMarkdown and FullMarkdown are thin views
// over MdLayout: one child of a text component that lays the markdown out, paints it and runs its link clicks. Included from
// Shared.h, ahead of every component file, so it uses nothing from an unnamed namespace; MdLayout's functions are defined later
// in the same translation unit (MdLayout.cpp).
//
// Colours follow MarkDownRenderer (Ruling M6): under an OpenUI look the theme's tokens; under a host look the light tokens with
// every colour the layout reads derived from the host's own colours (code ground and text and the task box included). Both views and MarkDownRenderer go through mdApplyTokens, so
// the rule lives in one place. A link click sends `OpenUrl(href)` through Runtime::trigger and opens nothing itself.

namespace openui::render::markdown
{
    /** True when an OpenUILookAndFeel is in force at `c` (its own, else its nearest ancestor's). Otherwise a host look is. */
    inline bool mdUnderOpenUILook (const juce::Component& c)
    {
        for (const juce::Component* p = &c; p != nullptr; p = p->getParentComponent())
            if (dynamic_cast<const theme::OpenUILookAndFeel*> (&p->getLookAndFeel()) != nullptr)
                return true;

        return false;
    }

    /** The colours Markdown derives from a host look: the only token fields it changes. */
    struct MdHostColours
    {
        juce::Colour ground, field, ink, secondaryInk, hairline, border, link, display, codePlain, primary, onPrimary;
        bool operator== (const MdHostColours&) const = default;
    };

    /** Kept by a view, because the layout holds a pointer to the tokens it was given. */
    struct MdHostTokens
    {
        theme::Tokens tokens {};
        MdHostColours colours {};   // what `tokens` was built from, so an unchanged look costs a compare, not a token copy
        bool valid = false;
    };

    /** The tokens `layout` should be set up with for `owner` now, and sets them on it. `ink` is the body text colour the owner
        resolved. Under a host look the light tokens are rebuilt from the host's colours: `fill` is the surface the text sits on
        (the window background when none is given), so the field, ink, secondary ink, link, rules and quote bar all come from the
        same look and stay readable on it. The layout empties its cache when a colour moved. */
    inline const theme::Tokens& mdApplyTokens (MdLayout& layout, MdHostTokens& host, const juce::Component& owner, juce::Colour ink,
                                               std::optional<juce::Colour> fill = std::nullopt)
    {
        if (mdUnderOpenUILook (owner))
        {
            const auto& t = theme::themeOf (owner);
            layout.setTokens (t, ink, theme::secondaryInkOf (owner));
            return t;
        }

        const auto& look = owner.getLookAndFeel();
        const auto background = look.findColour (juce::ResizableWindow::backgroundColourId);
        const auto primary = look.findColour (juce::TextButton::buttonOnColourId);
        // The code ground and its text, and the checked task box (Track 2 review M-10): a sunk patch of the host's own ground with the
        // host's ink on it, and the host's "on" button colour with whichever of black or white reads on it.
        const MdHostColours next { background, fill.value_or (background), ink, theme::secondaryInkOf (owner),
                                   ink.withAlpha (0.2f), ink.withAlpha (0.35f), look.findColour (juce::HyperlinkButton::textColourId),
                                   background.interpolatedWith (ink, 0.08f), ink, primary, primary.contrasting (1.0f) };

        if (! host.valid || host.colours != next)   // the whole token set is copied only when a host colour moved (final review M-6)
        {
            auto tokens = theme::themeOf (owner);
            tokens.ground = next.ground;
            tokens.field = next.field;
            tokens.ink = next.ink;
            tokens.secondaryInk = next.secondaryInk;
            tokens.hairline = next.hairline;
            tokens.border = next.border;
            tokens.link = next.link;
            tokens.display = next.display;
            tokens.codePlain = next.codePlain;
            tokens.primary = next.primary;
            tokens.onPrimary = next.onPrimary;
            host.tokens = std::move (tokens);
            host.colours = next;
            host.valid = true;
            layout.dropThemeCache();
        }

        layout.setTokens (host.tokens, ink, host.tokens.secondaryInk);
        return host.tokens;
    }

    /** The click path of a Button's OpenUrl action: the host decides what opens. Nothing is touched after trigger(), which may
        delete the Panel and the view that called this. */
    inline void mdOpenLink (lang::Runtime* runtime, const juce::String& formName, const juce::String& href)
    {
        if (runtime == nullptr)
            return;

        auto* action = new lang::ActionValue();
        lang::ActionStep step;
        step.action = "OpenUrl";
        step.args.add (href);
        action->steps.push_back (std::move (step));
        runtime->trigger (href, formName, juce::var (action));
    }

    //==========================================================================
    /** One piece of markdown text. Sized by heightFor and naturalWidth, painted over its whole area, and transparent to the mouse
        except over a link, so a card or a row that holds it still gets every other click. */
    class MdTextView : public juce::Component
    {
    public:
        explicit MdTextView (MdProfile p)  : profile (p) {}

        /** The document. The same text again does nothing (no parse, no layout, no callback). */
        void setMarkdown (const juce::String& text)
        {
            if (parsed && text == shown)
                return;

            parsed = true;
            shown = text;
            layout.setMarkdown (text, profile);
            changed();
        }

        /** The base text (size in px, heavy, line height as a multiple of the size). The same again does nothing. */
        void setBase (float sizePixels, bool heavy, float lineHeight)
        {
            if (juce::exactlyEqual (sizePixels, baseSize) && heavy == baseHeavy && juce::exactlyEqual (lineHeight, baseLine))
                return;

            baseSize = sizePixels;
            baseHeavy = heavy;
            baseLine = lineHeight;
            layout.setBase (sizePixels, heavy, lineHeight);
            changed();
        }

        /** Where a link click goes (the Panel's runtime and the enclosing form's name). */
        void setLinkTarget (lang::Runtime* r, const juce::String& form)
        {
            runtime = r;
            formName = form;
        }

        /** Text that ends at the right edge when it is narrower than the view (a right hand cell). */
        void setRightAligned (bool right)
        {
            if (right != rightAligned)
            {
                rightAligned = right;
                repaint();
            }
        }

        /** The body text colour, when the owner knows it better than the look does (a card paints it fainter when disabled). The
            default is the text colour of the parent Label, else the look's. */
        void setInkSource (std::function<juce::Colour()> source)
        {
            inkSource = std::move (source);
            repaint();
        }

        int heightFor (int width)
        {
            applyTokens();
            return layout.heightFor (std::max (1, width));
        }

        int naturalWidth()
        {
            applyTokens();
            return layout.naturalWidth();
        }

        const juce::String& markdown() const noexcept   { return shown; }
        juce::String plainText() const                  { return layout.plainText(); }
        int layoutsComputed() const noexcept            { return layout.layoutsComputed(); }

        //======================================================================
        // What a test (or a screen reader) can read without a mouse.
        int linkCount()
        {
            placeNow();
            return (int) layout.links().size();
        }

        juce::Rectangle<float> linkBounds (int index)
        {
            placeNow();
            const auto& all = layout.links();
            return index >= 0 && index < (int) all.size() ? all[(size_t) index].bounds.translated (originOf().x, originOf().y) : juce::Rectangle<float>();
        }

        /** Runs what a click on that link runs; false for an index with no link. */
        bool clickLink (int index)
        {
            placeNow();
            const auto& all = layout.links();

            if (index < 0 || index >= (int) all.size())
                return false;

            const auto href = all[(size_t) index].href;
            mdOpenLink (runtime, formName, href);   // may delete this view
            return true;
        }

        std::vector<juce::Colour> textColours()
        {
            placeNow();
            return layout.textColours();
        }

        /** The tokens the layout reads now, for tests: a host look's are derived from its own colours, not the light theme's. */
        theme::Tokens activeTokens()
        {
            placeNow();
            return host.valid ? host.tokens : theme::themeOf (*this);
        }

        std::vector<juce::Font> textFonts()
        {
            placeNow();
            return layout.textFonts();
        }

        //======================================================================
        void paint (juce::Graphics& g) override
        {
            applyTokens();
            layout.paint (g, area());
        }

        /** The layout is placed again on every hit test, deliberately: a parent asks heightFor() at other widths while it lays out, which
            re-places the shared layout, so the placement left by resized() cannot be trusted here. placeNow() is a cache hit (the same
            width and tokens), so the cost per mouse move is two comparisons (Track 2 review M-5). */
        bool hitTest (int x, int y) override
        {
            placeNow();
            return layout.linkAt (juce::Point<float> ((float) x, (float) y) - originOf()).has_value();
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            placeNow();   // hitTest places first in practice; placing here too keeps these two correct on their own (M-6)
            setMouseCursor (layout.linkAt (e.position - originOf()).has_value() ? juce::MouseCursor::PointingHandCursor
                                                                                : juce::MouseCursor::NormalCursor);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasDraggedSinceMouseDown())
                return;

            placeNow();

            if (const auto href = layout.linkAt (e.position - originOf()))
            {
                const auto target = *href;   // copies: nothing of this view is read after the click
                mdOpenLink (runtime, formName, target);
            }
        }

        void lookAndFeelChanged() override
        {
            applyTokens();
            repaint();
        }

        void parentHierarchyChanged() override  { applyTokens(); }

    private:
        juce::Rectangle<int> area()
        {
            auto bounds = getLocalBounds();

            if (rightAligned)
                bounds = bounds.removeFromRight (std::min (bounds.getWidth(), layout.naturalWidth() + 2));   // +2: never wraps at its own width

            return bounds;
        }

        juce::Point<float> originOf()  { return area().getPosition().toFloat(); }

        void placeNow()
        {
            applyTokens();
            layout.heightFor (std::max (1, area().getWidth()));
        }

        juce::Colour ink() const
        {
            if (inkSource)
                return inkSource();

            if (auto* label = dynamic_cast<const juce::Label*> (getParentComponent()))
                return label->findColour (juce::Label::textColourId);

            return getLookAndFeel().findColour (juce::Label::textColourId);
        }

        /** Tokens and ink as the look resolves them now; the layout empties its cache when any changed. Called from paint() and
            every look hook, never cached across one (the theme contract). */
        void applyTokens()  { mdApplyTokens (layout, host, *this, ink()); }

        void changed()
        {
            repaint();
        }

        const MdProfile profile;
        MdLayout layout;
        MdHostTokens host;
        juce::String shown;
        bool parsed = false, rightAligned = false, baseHeavy = false;
        float baseSize = 16.0f, baseLine = 1.5f;
        lang::Runtime* runtime = nullptr;
        juce::String formName;
        std::function<juce::Colour()> inkSource;
    };

    /** The inlineOnly profile: bold, italic, code, links, strike and citations; headings and lists run inline. One line or wrapped,
        as the host asks. Used by Text, BoldText, InlineHeader, EntityList, OptionCards, IconText and ImageText. */
    class InlineMarkdown final : public MdTextView
    {
    public:
        InlineMarkdown()  : MdTextView (MdProfile::inlineOnly) {}
    };

    /** The textContent profile: GFM blocks, tables, task lists, line breaks and `$$` math as source. Used by TextContent, the
        Callout description and a step's details. */
    class FullMarkdown final : public MdTextView
    {
    public:
        FullMarkdown()  : MdTextView (MdProfile::textContent) {}
    };
}
