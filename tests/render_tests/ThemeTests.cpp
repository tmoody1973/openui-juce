#include "FormTestHarness.h"
#include "SnapshotCompare.h"

#include <tuple>

using namespace openui;
using namespace openui::formtest;

// Task 0.1 (MOO-948): the theme tokens, the one OpenUILookAndFeel, themeOf and Panel::setTheme. Light and dark values are
// the approved mockups'; the high-contrast set, the chart palette, the device kinds and the role tones are proposed
// (m5-rulings.md Ruling 1) and are held here to the pass marks in the plan's Global Constraints.
//
// The M3 combo pop-up rule ("comboPopupStillParentedInWindow") already has a test: "popupsStayInTheWindow" in the
// "EditableTable interaction" group, which asks the look a Select's ComboBox really uses. It is not duplicated here.

namespace
{
    using theme::Theme;

    constexpr std::array<Theme, 3> thAllThemes { Theme::light, Theme::dark, Theme::highContrast };

    juce::String thName (Theme t)  { return theme::folderName (t); }

    using ThNamed = std::pair<const char*, juce::Colour>;

    struct ThPair
    {
        juce::String name;
        juce::Colour fore, ground;
    };

    /** The three surfaces text sits on directly: the page, a panel or card, a field. */
    std::vector<std::pair<const char*, juce::Colour>> thSurfaces (const theme::Tokens& t)
    {
        return { { "ground", t.ground }, { "panel", t.panel }, { "field", t.field } };
    }

    std::vector<std::pair<const char*, const theme::Tone*>> thTones (const theme::Tokens& t)
    {
        return { { "neutral", &t.neutral }, { "info", &t.info }, { "success", &t.success },
                 { "warning", &t.warning }, { "danger", &t.danger }, { "inverted", &t.inverted } };
    }

    /** Collects every component under `root`, `root` included. */
    void thCollect (juce::Component& root, std::vector<juce::Component*>& out)
    {
        out.push_back (&root);

        for (auto* child : root.getChildren())
            thCollect (*child, out);
    }

    /** Counts the look changes JUCE sends it. */
    struct ThLookCounter final : juce::Component
    {
        int changes = 0;
        void lookAndFeelChanged() override  { ++changes; }
    };
}

struct ThemeTests : juce::UnitTest
{
    ThemeTests() : juce::UnitTest ("Theme", "render") {}

    void expectAtLeast (double ratio, double floor, const juce::String& what)
    {
        expect (ratio >= floor, "contrast " + what + ": " + juce::String (ratio, 2) + " < " + juce::String (floor, 1));
    }

    void expectPairs (const std::vector<ThPair>& pairs, double floor, const juce::String& label)
    {
        for (const auto& p : pairs)
            expectAtLeast (fmContrast (p.fore, p.ground), floor, label + " " + p.name);
    }

    void runTest() override
    {
        beginTest ("lightTokensMatchMockups: every light value is docs/mockups/light :root's");
        {
            const auto& t = theme::tokensFor (Theme::light);
            const std::pair<const char*, std::pair<juce::Colour, juce::uint32>> values[] = {
                { "ground", { t.ground, 0xffe8e4dc } },       { "panel", { t.panel, 0xfff4f1eb } },
                { "field", { t.field, 0xfffbfaf7 } },         { "hairline", { t.hairline, 0xffcbc5ba } },
                { "ink", { t.ink, 0xff1d1e20 } },             { "muted", { t.muted, 0xff5a564f } },
                { "hint", { t.hint, 0xff6a665e } },           { "key", { t.key, 0xff2c2e31 } },
                { "keyInk", { t.keyInk, 0xfff3efe8 } },       { "keyMuted", { t.keyMuted, 0xffb8b2a8 } },
                { "functionKey", { t.functionKey, 0xffd8d3c9 } }, { "display", { t.display, 0xff0f1011 } },
                { "displayInk", { t.displayInk, 0xfff3efe8 } }, { "displayDim", { t.displayDim, 0xff9a958c } },
                { "segOff", { t.segOff, 0xff232528 } },       { "dashedOutline", { t.dashedOutline, 0xffa8a196 } },
                { "accent", { t.accent, 0xffff7a45 } },       { "meter", { t.meter, 0xff3ed6b5 } },
            };

            for (const auto& [name, v] : values)
                expect (v.first == juce::Colour (v.second), juce::String ("light ") + name + " is " + v.first.toDisplayString (false)
                                                              + ", not " + juce::Colour (v.second).toDisplayString (false));
        }

        beginTest ("darkTokensMatchMockups: the charcoal mockups' values");
        {
            const auto& t = theme::tokensFor (Theme::dark);
            const std::pair<const char*, std::pair<juce::Colour, juce::uint32>> values[] = {
                { "ground", { t.ground, 0xff121314 } },   { "panel", { t.panel, 0xff1b1d1f } },
                { "ink", { t.ink, 0xfff3efe8 } },         { "accent", { t.accent, 0xffff7a45 } },
                { "meter", { t.meter, 0xff3ed6b5 } },     { "hairline", { t.hairline, 0xff2a2d30 } },
                { "border", { t.border, 0xff34383c } },   { "muted", { t.muted, 0xff9ba1a6 } },
                { "secondaryInk", { t.secondaryInk, 0xffb4babf } },
            };

            for (const auto& [name, v] : values)
                expect (v.first == juce::Colour (v.second), juce::String ("dark ") + name + " is " + v.first.toDisplayString (false)
                                                             + ", not " + juce::Colour (v.second).toDisplayString (false));
        }

        beginTest ("highContrastPairsMeetPassMarks: text and icons 7:1, outlines and focus 4.5:1");
        {
            const auto& t = theme::tokensFor (Theme::highContrast);
            std::vector<ThPair> text, outlines;

            for (const auto& [surface, ground] : thSurfaces (t))
            {
                const auto on = [s = juce::String (surface)] (const juce::String& what) { return what + " on " + s; };

                for (const auto& [name, colour] : std::initializer_list<ThNamed> { { "ink", t.ink }, { "secondary ink", t.secondaryInk },
                                                    { "muted", t.muted }, { "hint", t.hint }, { "link", t.link } })
                    text.push_back ({ on (name), colour, ground });

                for (const auto& [name, tone] : thTones (t))
                    if (tone != &t.inverted)   // inverted text is drawn only on its own fill
                        text.push_back ({ on (juce::String (name) + " ink"), tone->ink, ground });

                for (const auto& [name, colour] : std::initializer_list<ThNamed> { { "hairline", t.hairline }, { "border", t.border },
                                                    { "dashed outline", t.dashedOutline }, { "focus", t.focus } })
                    outlines.push_back ({ on (name), colour, ground });
            }

            for (const auto& [name, tone] : thTones (t))
                text.push_back ({ (juce::String (name) + " ink on its fill"), tone->ink, tone->fill });

            text.push_back ({ "key-ink on key", t.keyInk, t.key });
            text.push_back ({ "key-muted on key", t.keyMuted, t.key });
            text.push_back ({ "ink on function key", t.ink, t.functionKey });
            text.push_back ({ "display-ink on display", t.displayInk, t.display });
            text.push_back ({ "display-dim on display", t.displayDim, t.display });
            text.push_back ({ "on-primary on primary", t.onPrimary, t.primary });
            text.push_back ({ "on-primary on selection", t.onPrimary, t.selection });

            for (const auto& [name, colour] : std::initializer_list<ThNamed> { { "code plain", t.codePlain }, { "code keyword", t.codeKeyword },
                                                { "code string", t.codeString }, { "code comment", t.codeComment },
                                                { "code number", t.codeNumber } })
            {
                text.push_back ({ (juce::String (name) + " on display"), colour, t.display });   // code sits on `display`
                text.push_back ({ (juce::String (name) + " on code highlight"), colour, t.codeHighlight });   // and, selected, on the highlight (TextBlocks.cpp:205)
            }

            // Design section 4: tone accents are "text and icons" (7:1), and the destructive button is onPrimary text on the
            // danger fill.
            for (const auto& [surface, ground] : thSurfaces (t))
                for (const auto& [name, tone] : thTones (t))
                    if (tone != &t.inverted)
                        text.push_back ({ juce::String (name) + " accent on " + surface, tone->accent, ground });

            text.push_back ({ "on-primary on danger fill", t.onPrimary, t.danger.accent });

            expectPairs (text, 7.0, "high contrast");
            expectPairs (outlines, 4.5, "high contrast");
            logMessage ("high contrast: " + juce::String ((int) text.size()) + " text pairs, " + juce::String ((int) outlines.size()) + " outline pairs");
        }

        beginTest ("highContrastFocusRingIsAtLeast2px");
        {
            expect (theme::tokensFor (Theme::highContrast).focusWidth >= 2.0f,
                    "the focus ring is " + juce::String (theme::tokensFor (Theme::highContrast).focusWidth) + " px");
        }

        beginTest ("highContrastSeriesMarksAreDistinct: 11 different dash-and-marker pairs");
        {
            const auto& marks = theme::tokensFor (Theme::highContrast).seriesMarks;

            for (size_t i = 0; i < marks.size(); ++i)
                for (size_t j = i + 1; j < marks.size(); ++j)
                    expect (marks[i].dash != marks[j].dash || marks[i].marker != marks[j].marker,
                            "series " + juce::String ((int) i) + " and " + juce::String ((int) j) + " share a mark");

            for (const auto th : { Theme::light, Theme::dark })
                for (const auto& m : theme::tokensFor (th).seriesMarks)
                    expect (m.dash.empty() && m.marker == theme::MarkerShape::circle, thName (th) + ": solid lines and round dots");
        }

        beginTest ("chartPaletteMeetsItsFloorInEveryTheme: 3:1 on the panel in light and dark, 4.5:1 in high contrast");
        {
            for (const auto th : thAllThemes)
            {
                const auto& t = theme::tokensFor (th);
                const auto floor = th == Theme::highContrast ? 4.5 : 3.0;

                for (size_t i = 0; i < t.chart.size(); ++i)
                    expectAtLeast (fmContrast (t.chart[i], t.panel), floor, thName (th) + " chart " + juce::String ((int) i) + " on panel");

                for (size_t i = 0; i < t.chart.size(); ++i)
                    for (size_t j = i + 1; j < t.chart.size(); ++j)
                        expect (t.chart[i] != t.chart[j], thName (th) + ": chart " + juce::String ((int) i) + " repeats " + juce::String ((int) j));
            }
        }

        beginTest ("deviceKindsAreDistinct: pads, synth, effect and master differ in every theme");
        {
            for (const auto th : thAllThemes)
            {
                const auto& t = theme::tokensFor (th);
                const std::array<juce::Colour, 4> kinds { t.devicePads, t.deviceSynth, t.deviceEffect, t.deviceMaster };

                for (size_t i = 0; i < kinds.size(); ++i)
                {
                    expect (kinds[i] != t.accent, thName (th) + ": a device kind is the accent, which is kept for live or just changed");

                    for (size_t j = i + 1; j < kinds.size(); ++j)
                        expect (kinds[i] != kinds[j], thName (th) + ": device kinds " + juce::String ((int) i) + " and " + juce::String ((int) j) + " match");
                }
            }
        }

        beginTest ("textRolesAre4point5to1: ink, muted, hint, secondaryInk, link and tone inks on their grounds, in every theme");
        {
            for (const auto th : thAllThemes)
            {
                const auto& t = theme::tokensFor (th);
                std::vector<ThPair> pairs;

                for (const auto& [surface, ground] : thSurfaces (t))
                {
                    const juce::String s (surface);
                    pairs.push_back ({ ("ink on " + s), t.ink, ground });
                    pairs.push_back ({ ("muted on " + s), t.muted, ground });
                    pairs.push_back ({ ("hint on " + s), t.hint, ground });
                    pairs.push_back ({ ("secondaryInk on " + s), t.secondaryInk, ground });
                    pairs.push_back ({ ("link on " + s), t.link, ground });
                }

                for (const auto& [name, tone] : thTones (t))
                    pairs.push_back ({ (juce::String (name) + " ink on its fill"), tone->ink, tone->fill });

                pairs.push_back ({ "on-primary on primary", t.onPrimary, t.primary });
                expectPairs (pairs, 4.5, thName (th));
            }
        }

        beginTest ("cornersAndTypeAreTheSameInEveryTheme: 2, 3 and 4 px corners; the mockups' type sizes");
        {
            const auto& light = theme::tokensFor (Theme::light);
            const auto eq = [] (float x, float y) { return juce::exactlyEqual (x, y); };
            expect (eq (light.radiusSmall, 2.0f) && eq (light.radiusMedium, 3.0f) && eq (light.radiusLarge, 4.0f), "light corners are 2, 3 and 4 px");
            const auto& ty = light.type;
            expect (eq (ty.body.size, 14.0f) && eq (ty.tiny.size, 9.5f) && eq (ty.tiny.tracking, 1.1f) && ty.tiny.upper && ty.tiny.weight == 600
                        && eq (ty.tag.size, 9.0f) && ty.tag.upper && ty.tag.weight == 700 && eq (ty.key.size, 12.0f) && ty.key.weight == 600
                        && eq (ty.value.size, 11.0f) && ty.value.mono && eq (ty.step.size, 12.5f) && eq (ty.step.lineHeight, 1.45f)
                        && eq (ty.mark.size, 16.0f) && ty.mark.weight == 700,
                    "the type roles are the mockups'");

            for (const auto th : { Theme::dark, Theme::highContrast })
            {
                const auto& t = theme::tokensFor (th);
                expect (eq (t.radiusSmall, light.radiusSmall) && eq (t.radiusMedium, light.radiusMedium) && eq (t.radiusLarge, light.radiusLarge),
                        thName (th) + " uses the light corners");
                expect (eq (t.type.body.size, ty.body.size) && eq (t.type.tiny.size, ty.tiny.size) && eq (t.type.step.lineHeight, ty.step.lineHeight)
                            && eq (t.type.mark.size, ty.mark.size),
                        thName (th) + " uses the light type");
            }

            expect (theme::folderName (Theme::light) == "light" && theme::folderName (Theme::dark) == "dark"
                        && theme::folderName (Theme::highContrast) == "contrast", "folder names");
        }

        beginTest ("themeOfFallsBackToLight: a component under no OpenUILookAndFeel reads the light tokens");
        {
            juce::Component bare;
            expect (&theme::themeOf (bare) == &theme::tokensFor (Theme::light), "a bare component gets the light tokens");

            theme::OpenUILookAndFeel dark (Theme::dark);
            juce::Component parent, child;
            parent.addChildComponent (child);
            parent.setLookAndFeel (&dark);
            expect (&theme::themeOf (child) == &theme::tokensFor (Theme::dark), "a child under the dark look reads dark");
            expect (dark.findColour (juce::Label::textColourId) == theme::tokensFor (Theme::dark).ink, "the look's text colour is the dark ink");
            expect (dark.findColour (juce::ResizableWindow::backgroundColourId) == theme::tokensFor (Theme::dark).panel,
                    "the look's window colour is the dark panel");
            parent.setLookAndFeel (nullptr);
        }

        beginTest ("defaultThemeIsLight: a new Panel is light");
        {
            FmHarness h;
            expect (h.panel.theme() == Theme::light, "the Panel's theme is light");
            expect (&theme::themeOf (h.panel) == &theme::tokensFor (Theme::light), "the Panel reads the light tokens");
            expect (h.panel.findColour (juce::Label::textColourId) == theme::tokensFor (Theme::light).ink, "text is the light ink");
        }

        beginTest ("setThemeReachesEveryChild: a nested Stack sample, every component answers the new theme");
        {
            FmHarness h;
            h.load ("root = Stack([row, b])\n"
                    "row = Stack([t, inner], \"row\")\n"
                    "inner = Stack([a, c])\n"
                    "t = TextContent(\"Hello\")\n"
                    "a = Button(\"one\")\n"
                    "c = TextContent(\"Deep\")\n"
                    "b = Button(\"two\")\n");

            std::vector<juce::Component*> all;
            thCollect (h.panel, all);
            expect (all.size() > 8, "the sample built a tree: " + juce::String ((int) all.size()) + " components");

            // A descendant that holds the Panel's light look explicitly must not stay on it after a switch.
            auto* deep = h.at ("c");
            expect (deep != nullptr, "the deep text was built");

            if (deep != nullptr)
                deep->setLookAndFeel (&h.panel.getLookAndFeel());

            for (const auto target : { Theme::dark, Theme::highContrast, Theme::light, Theme::dark })
            {
                h.panel.setTheme (target);
                expect (h.panel.theme() == target, "the Panel says " + thName (target));
                std::vector<juce::Component*> now;
                thCollect (h.panel, now);
                int wrong = 0;

                for (auto* c : now)
                    if (&theme::themeOf (*c) != &theme::tokensFor (target))
                        ++wrong;

                expect (wrong == 0, juce::String (wrong) + " of " + juce::String ((int) now.size()) + " components do not answer " + thName (target));
            }

            ThLookCounter counter;
            h.panel.addChildComponent (counter);
            const auto before = counter.changes;
            h.panel.setTheme (h.panel.theme());
            expect (counter.changes == before, "setTheme with the current theme sends no look change");
            h.panel.setTheme (Theme::light);
            expect (counter.changes == before + 1, "a real switch sends exactly one: " + juce::String (counter.changes - before));
            h.panel.removeChildComponent (&counter);
        }

        privateLookPixels();
    }

    /** The largest per-channel gap between two opaque colours. */
    static int gap (juce::Colour a, juce::Colour b)
    {
        return std::max ({ std::abs ((int) a.getRed() - (int) b.getRed()), std::abs ((int) a.getGreen() - (int) b.getGreen()),
                           std::abs ((int) a.getBlue() - (int) b.getBlue()) });
    }

    /** One snapshot at 4x, so a glyph stem is wide enough to hold a pixel of full coverage. */
    juce::Image paintedAt4x (const juce::String& program, Theme target, bool switchedLive)
    {
        FmHarness h;

        if (! switchedLive)
            h.panel.setTheme (target);

        h.load (program);

        if (switchedLive)
            h.panel.setTheme (target);

        fmPump (60);
        h.panel.flushForTesting();
        tests::renderAt (h.panel, 420);
        return h.panel.createComponentSnapshot (h.panel.getLocalBounds(), true, 4.0f);
    }

    /** I-2 (MOO-948): reads PAINTED pixels. A child that holds a private LookAndFeel (the choice groups' toggle buttons) must
        still paint its description in the theme's secondaryInk and its switch thumb in the theme's `field`, whether the Panel
        was loaded in that theme or switched to it afterwards. The description is found by painting the same group twice with
        different description text of one line each: the pixels that differ are the description's glyphs, and the one furthest
        from the background is a full-coverage pixel, which must be the token. The thumb is a run of `field` pixels in the
        left 60 px (240 at 4x), where only the switch draws. */
    void privateLookPixels()
    {
        const auto switches = [] (const juce::String& d1, const juce::String& d2)
        {
            return "root = SwitchGroup(\"prefs\", [a, b], \"clear\")\n"
                   "a = SwitchItem(\"Email\", \"" + d1 + "\", \"email\", true)\n"
                   "b = SwitchItem(\"Text\", \"" + d2 + "\", \"sms\", false)\n";
        };
        const auto boxes = [] (const juce::String& d1, const juce::String& d2)
        {
            return "root = Stack([g, r])\n"
                   "g = CheckBoxGroup(\"topics\", [a, b])\n"
                   "a = CheckBoxItem(\"News\", \"" + d1 + "\", \"news\")\n"
                   "b = CheckBoxItem(\"Tips\", \"" + d2 + "\", \"tips\")\n"
                   "r = RadioGroup(\"plan\", [c, d], \"free\")\n"
                   "c = RadioItem(\"Free\", \"" + d1 + "\", \"free\")\n"
                   "d = RadioItem(\"Pro\", \"" + d2 + "\", \"pro\")\n";
        };

        for (const bool isSwitch : { true, false })
            for (const auto target : thAllThemes)
                for (const bool switchedLive : { false, true })
                {
                    const juce::String group = isSwitch ? "SwitchGroup" : "CheckBoxGroup and RadioGroup";
                    beginTest ("privateLookChildrenPaintThemeTokens: " + group + " in " + thName (target)
                               + (switchedLive ? ", switched live" : ", loaded there"));
                    const auto& t = theme::tokensFor (target);
                    const auto program = [&] (const juce::String& a, const juce::String& b) { return isSwitch ? switches (a, b) : boxes (a, b); };
                    const auto one = paintedAt4x (program ("Order updates by email", "Delivery alerts by text"), target, switchedLive);
                    const auto two = paintedAt4x (program ("Notes on the weekly email", "Reminders sent by texts"), target, switchedLive);
                    expect (one.getBounds() == two.getBounds(), group + " in " + thName (target) + ": the two renders differ in size");

                    const auto background = one.getPixelAt (2, 2);
                    int furthest = -1, thumbPixels = 0;
                    juce::Colour furthestColour = background;

                    for (int y = 0; y < std::min (one.getHeight(), two.getHeight()); ++y)
                        for (int x = 0; x < std::min (one.getWidth(), two.getWidth()); ++x)
                        {
                            const auto p = one.getPixelAt (x, y);

                            if (gap (p, two.getPixelAt (x, y)) > 8 && gap (p, background) > furthest)
                            {
                                furthest = gap (p, background);
                                furthestColour = p;
                            }

                            if (x < 240 && gap (p, t.field) <= 2)
                                ++thumbPixels;
                        }

                    expect (furthest > 0, group + " in " + thName (target) + ": the descriptions painted nothing");
                    expect (gap (furthestColour, t.secondaryInk) <= 8, group + " in " + thName (target) + ": the description ink is "
                                + furthestColour.toDisplayString (false) + ", not the secondary ink " + t.secondaryInk.toDisplayString (false));

                    if (isSwitch && gap (t.field, background) > 2)
                        expect (thumbPixels >= 400, group + " in " + thName (target) + ": " + juce::String (thumbPixels)
                                                    + " thumb pixels in the field colour " + t.field.toDisplayString (false));
                }
    }
};

static ThemeTests themeTests;

// Task 0.5 (MOO-948): card-slot context for prop injection (m5-rulings.md Ruling 10; reference research 23.2 and 19). A card
// block sets RenderContext::cardSlot per slot and the standard components read it; the cards come in Track 3, so the test
// stands in a container of its own, registered here and nowhere else.

namespace
{
    constexpr const char* csSlotSchema = R"({"type":"array","items":{}})";

    /** The test-only card: four slots, the first three set a CardSlot, `plain` sets none. Its slot children sit in one column. */
    struct CsCard final : render::RenderedComponent
    {
        CsCard()  { setSize (400, 600); }

        void update (const render::ComponentProps&, const render::RenderContext&) override {}

        void adjustSlotContext (const juce::String& slot, render::RenderContext& ctx) override
        {
            if (slot == "body")        ctx.cardSlot = render::CardSlot::compositeBody;
            else if (slot == "footer") ctx.cardSlot = render::CardSlot::compositeFooter;
            else if (slot == "rhs")    ctx.cardSlot = render::CardSlot::snippetRhs;
        }

        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            for (auto* old : all)
                if (old != nullptr)
                    removeChildComponent (old);

            slots[slot] = children;
            all.clear();

            for (const auto& entry : slots)
                for (auto* child : entry.second)
                    if (child != nullptr)
                    {
                        addAndMakeVisible (child);
                        all.push_back (child);
                    }

            resized();
        }

        void resized() override
        {
            int y = 0;

            for (auto* child : all)
            {
                if (auto* r = dynamic_cast<render::RenderedComponent*> (child))
                {
                    const auto h = r->getPreferredHeight (getWidth());
                    child->setBounds (0, y, getWidth(), h);
                    y += h;
                }
            }
        }

        std::map<juce::String, std::vector<juce::Component*>> slots;
        std::vector<juce::Component*> all;
    };

    struct CsNoTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }
        void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override  { done ({}); }
    };

    struct CsHarness
    {
        CsHarness() : registry (makeRegistry()), panel (registry, {}, tools)
        {
            panel.setSize (400, 600);
        }

        static render::ComponentRegistry makeRegistry()
        {
            render::ComponentRegistry r;
            render::registerStandardComponents (r);
            const auto schema = juce::String ("{\"type\":\"object\",\"properties\":{\"body\":") + csSlotSchema + ",\"footer\":" + csSlotSchema
                                + ",\"rhs\":" + csSlotSchema + ",\"plain\":" + csSlotSchema + "}}";
            r.add (render::ComponentDef { "CsCard", juce::JSON::parse (schema), "test card", { "body", "footer", "rhs", "plain" },
                                          [] { return std::make_unique<CsCard>(); } });
            return r;
        }

        void load (const juce::String& program)
        {
            panel.push (program);
            panel.end();
            panel.flushForTesting();
        }

        void patch (const juce::String& text)
        {
            panel.applyPatch (text);
            panel.flushForTesting();
        }

        render::RenderedComponent* at (const juce::String& address)  { return panel.reconciler().find (address); }

        render::ComponentRegistry registry;
        CsNoTools tools;
        render::Panel panel;
    };

    void csLabels (juce::Component* c, std::vector<juce::Label*>& out)
    {
        if (c == nullptr)
            return;

        for (auto* child : c->getChildren())
        {
            if (auto* label = dynamic_cast<juce::Label*> (child))
                out.push_back (label);

            csLabels (child, out);
        }
    }

    /** Font height in points of the first label under `address`, or -1. */
    float csPoints (CsHarness& h, const juce::String& address)
    {
        std::vector<juce::Label*> labels;
        csLabels (h.at (address), labels);
        return labels.empty() ? -1.0f : labels.front()->getFont().getHeightInPoints();
    }

    int csHeight (CsHarness& h, const juce::String& address)
    {
        auto* c = h.at (address);
        return c != nullptr ? c->getPreferredHeight (400) : -1;
    }

    int csLabelCount (CsHarness& h, const juce::String& address)
    {
        std::vector<juce::Label*> labels;
        csLabels (h.at (address), labels);
        return (int) labels.size();
    }

    /** `component` standalone, with `args`, measured by `measure`. */
    template <typename Measure>
    auto csStandalone (const juce::String& call, Measure measure)
    {
        CsHarness h;
        h.load ("root = " + call + "\n");
        return measure (h, "root");
    }

    /** `call` as a statement `x` inside the card's slot `slot` (body, footer, rhs or plain). */
    template <typename Measure>
    auto csInSlot (const juce::String& slot, const juce::String& call, Measure measure)
    {
        CsHarness h;
        const juce::String empty = "[]";
        auto arg = [&] (const char* name) { return slot == name ? juce::String ("[x]") : empty; };
        h.load ("root = CsCard(" + arg ("body") + ", " + arg ("footer") + ", " + arg ("rhs") + ", " + arg ("plain") + ")\nx = " + call + "\n");
        return measure (h, "x");
    }

}

struct CardSlotTests : juce::UnitTest
{
    CardSlotTests() : juce::UnitTest ("Card slot", "render") {}

    void expectNear (float a, float b, const juce::String& what)
    {
        expect (std::abs (a - b) < 0.01f && a > 0.0f, what + ": " + juce::String (a, 2) + " vs " + juce::String (b, 2));
    }

    void runTest() override
    {
        const auto points = [] (CsHarness& h, const juce::String& a) { return csPoints (h, a); };
        const auto height = [] (CsHarness& h, const juce::String& a) { return csHeight (h, a); };
        const auto textCall = [] (const char* name, const char* size) { return juce::String (name) + "(\"text\", \"Hi\", null, \"text\", \"" + size + "\")"; };

        beginTest ("textSizeIsXsInCompositeBody");
        {
            for (const auto* name : { "Text", "BoldText" })
            {
                const auto xs = csStandalone (textCall (name, "xs"), points);
                const auto lg = csStandalone (textCall (name, "lg"), points);
                expect (xs > 0.0f && xs < lg, juce::String (name) + ": xs is smaller than lg");
                expectNear (csInSlot ("body", textCall (name, "lg"), points), xs, juce::String (name) + " written lg, in the body");
            }
        }

        beginTest ("textSizeIsXsInSnippetRhs");
        {
            const auto xs = csStandalone (textCall ("BoldText", "xs"), points);
            expectNear (csInSlot ("rhs", textCall ("BoldText", "lg"), points), xs, "the snippet rhs");
            expectNear (csInSlot ("rhs", textCall ("Text", "lg"), points), csStandalone (textCall ("Text", "xs"), points), "the snippet rhs, Text");
        }

        beginTest ("textUnchangedInCompositeFooter");
        {
            const auto lg = csStandalone (textCall ("BoldText", "lg"), points);
            expectNear (csInSlot ("footer", textCall ("BoldText", "lg"), points), lg, "a footer price keeps its own size");
            expectNear (csInSlot ("plain", textCall ("BoldText", "lg"), points), lg, "a slot with no CardSlot keeps its own size");
        }

        beginTest ("listBlockIsSmallInBodyAndFooter");
        {
            const juce::String items = "ListBlock([a, b, c], \"number\"";
            const juce::String rows = "\na = ListItem(\"One\", \"first\")\nb = ListItem(\"Two\", \"second\")\nc = ListItem(\"Three\", \"third\")\n";
            const auto measure = [&] (const juce::String& slot, const juce::String& size)
            {
                CsHarness h;
                const juce::String call = items + (size.isEmpty() ? juce::String() : ", \"" + size + "\"") + ")";

                if (slot.isEmpty())
                    h.load ("root = " + call + rows);
                else
                    h.load ("root = CsCard(" + juce::String (slot == "body" ? "[x]" : "[]") + ", " + (slot == "footer" ? "[x]" : "[]") + ", [], "
                            + (slot == "plain" ? "[x]" : "[]") + ")\nx = " + call + rows);

                return csHeight (h, slot.isEmpty() ? "root" : "x");
            };

            const auto small = measure ({}, "small");
            const auto normal = measure ({}, "default");
            expect (small > 0 && small < normal, "small is shorter than default: " + juce::String (small) + " vs " + juce::String (normal));
            expectEquals (measure ("body", "default"), small, "body");
            expectEquals (measure ("footer", "default"), small, "footer");
            expectEquals (measure ("plain", "default"), normal, "no CardSlot");
        }

        beginTest ("entityListIsSmallWithNoHeaderOrFooterInBody");
        {
            const juce::String rowsAndEdges = "EntityList([r1], \"default\", { left: \"Metric\", right: \"Value\" }, { left: \"Total\", right: \"9\" })\n"
                                              "r1 = { left: \"Plan\", right: \"Team\" }\n";
            CsHarness plain;
            plain.load ("root = " + rowsAndEdges);
            expectEquals (csLabelCount (plain, "root"), 6, "outside a card: header, row and footer, two labels each");

            for (const char* slot : { "body", "footer" })
            {
                CsHarness h;
                h.load ("root = CsCard(" + juce::String (juce::String (slot) == "body" ? "[x]" : "[]") + ", " + (juce::String (slot) == "footer" ? "[x]" : "[]")
                        + ", [], [])\nx = " + rowsAndEdges);
                expectEquals (csLabelCount (h, "x"), 2, juce::String (slot) + ": the row only, no header and no footer");
            }
        }

        beginTest ("tagBlockIsSmInBodyOnly");
        {
            const juce::String tags = "TagBlock([\"a\", \"b\"], \"";
            const auto sm = csStandalone (tags + "sm\")", height);
            const auto lg = csStandalone (tags + "lg\")", height);
            expect (sm > 0 && sm < lg, "sm is shorter than lg: " + juce::String (sm) + " vs " + juce::String (lg));
            expectEquals (csInSlot ("body", tags + "lg\")", height), sm, "body");
            expectEquals (csInSlot ("footer", tags + "lg\")", height), lg, "footer: only charts, lists and buttons change");
        }

        beginTest ("buttonIsSmallInBodyAndFooter");
        {
            const auto call = [] (const char* size) { return juce::String ("Button(\"Go\", null, \"primary\", \"default\", \"") + size + "\")"; };
            const auto small = csStandalone (call ("small"), height);
            const auto large = csStandalone (call ("large"), height);
            expect (small > 0 && small < large, "small is shorter than large: " + juce::String (small) + " vs " + juce::String (large));
            expectEquals (csInSlot ("body", call ("large"), height), small, "body");
            expectEquals (csInSlot ("footer", call ("large"), height), small, "footer");
            expectEquals (csInSlot ("plain", call ("large"), height), large, "no CardSlot");
        }

        beginTest ("cardSlotReachesEveryDescendant");
        {
            // Ruling 10: unlike the reference (direct children only), a Text inside a Stack inside the body is xs too.
            CsHarness h;
            h.load ("root = CsCard([s], [], [], [])\ns = Stack([x])\nx = BoldText(\"text\", \"Hi\", null, \"text\", \"lg\")\n");
            expectNear (csPoints (h, "x"), csStandalone (textCall ("BoldText", "xs"), points), "a BoldText nested in a Stack in the body");
        }

        beginTest ("cardSlotDoesNotLeakToSiblingSlots");
        {
            CsHarness h;
            h.load ("root = CsCard([b], [f], [], [p])\n"
                    "b = BoldText(\"text\", \"B\", null, \"text\", \"lg\")\n"
                    "f = BoldText(\"text\", \"F\", null, \"text\", \"lg\")\n"
                    "p = BoldText(\"text\", \"P\", null, \"text\", \"lg\")\n");
            const auto xs = csStandalone (textCall ("BoldText", "xs"), points);
            const auto lg = csStandalone (textCall ("BoldText", "lg"), points);
            expectNear (csPoints (h, "b"), xs, "body");
            expectNear (csPoints (h, "f"), lg, "footer, after the body was set");
            expectNear (csPoints (h, "p"), lg, "plain, after the body was set");
            expect (xs < lg, "the sizes differ, so the three checks above can tell the slots apart");
        }

        beginTest ("slotContextKeepsIdentityThroughReparses");
        {
            CsHarness h;
            h.load ("root = CsCard([x], [], [], [])\nx = BoldText(\"text\", \"Hi\", null, \"text\", \"lg\")\n");
            auto* before = h.at ("x");
            const auto builds = h.panel.reconciler().builds();
            expect (before != nullptr, "x was built");
            h.patch ("note = \"unrelated\"\n");
            expect (h.at ("x") == before, "the same component after a re-parse that changes nothing");
            h.patch ("x = BoldText(\"text\", \"Changed\", null, \"text\", \"lg\")\n");
            expect (h.at ("x") == before, "the same component after a re-parse that changes the slot's child");
            expectNear (csPoints (h, "x"), csStandalone (textCall ("BoldText", "xs"), points), "and it is still xs");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by either re-parse");

            // The slot itself changes while x's props do not: x moves from body to plain and back (the seenCardSlot clause).
            const auto xs = csStandalone (textCall ("BoldText", "xs"), points);
            const auto lg = csStandalone (textCall ("BoldText", "lg"), points);
            const auto updates = h.panel.reconciler().updates();
            h.patch ("root = CsCard([], [], [], [x])\n");
            expect (h.at ("x") == before, "the same component after it moves body -> plain");
            expectNear (csPoints (h, "x"), lg, "back to its own size (lg) outside the slot");
            expect (h.panel.reconciler().updates() > updates, "x was updated in place");
            h.patch ("root = CsCard([x], [], [], [])\n");
            expect (h.at ("x") == before, "the same component after it moves plain -> body");
            expectNear (csPoints (h, "x"), xs, "xs again in the body");
            expectEquals (h.panel.reconciler().builds(), builds, "still no component built");
        }
    }
};

static CardSlotTests cardSlotTests;
