#include "GalleryCatalog.h"
#include "FormTestHarness.h"
#include "ChoiceTestHelpers.h"
#include <openui_juce/components/ToneLabel.h>
#include <juce_gui_extra/juce_gui_extra.h>

using namespace openui;
using namespace openui::formtest;

// Task 5b (decision 008): the renderer is readable by default. Every sample of a built component is laid out at 480 px,
// snapshotted, and each visible piece of text is measured against the pixels just inside its own corners (WCAG 2).

namespace
{
    constexpr double ctBody = 4.5;
    constexpr double ctHighContrast = 7.0;   // the high-contrast theme: body, secondary and faded text alike
    constexpr int ctFetchDelayMs = 400;      // the canned picture arrives this long after it was asked for (longer than the old 100 ms pump)
    constexpr double ctDisabled = 3.0;       // a disabled control: WCAG exempts it; the floor is the readable minimum (m5-rulings.md)

    struct CtText
    {
        juce::Component* owner = nullptr;
        juce::String text, kind;
        juce::Colour colour;
        bool secondary = false;   // the reference fades it on purpose (ToneLabel::isSecondary, InkProbe::isSecondary): a theme token now
        bool disabled = false;
        bool ownGround = false;   // a control that paints its own fill under its text: the ground is read just inside its left edge
    };

    bool ctShownInside (const juce::Component* c, const juce::Component* root)
    {
        for (; c != nullptr; c = c->getParentComponent())
        {
            if (! c->isVisible())
                return false;

            if (c == root)
                return true;
        }

        return false;
    }

    /** The text colour each control paints with, and the strings it paints. A control that draws its own text in `paint()`
        (Button, Input) reports the colour through `InkProbe`: the same code path paint uses, not a guess from findColour. */
    void ctCollect (juce::Component* c, juce::Component* root, std::vector<CtText>& out)
    {
        if (! ctShownInside (c, root))
            return;

        // A probe whose text is in child Labels or an editor (a text block, a CodeBlock) is read through those children below.
        auto* probe = dynamic_cast<openui::render::InkProbe*> (c);

        if (probe != nullptr && probe->textInChildren())
            probe = nullptr;

        if (probe != nullptr)
        {
            if (const auto ink = probe->paintedInk())
            {
                const auto* button = dynamic_cast<juce::Button*> (c);
                const auto* editor = dynamic_cast<juce::TextEditor*> (c);
                out.push_back ({ c, button != nullptr ? button->getButtonText() : editor != nullptr ? editor->getTextToShowWhenEmpty() : juce::String(),
                                 button != nullptr ? "Button" : "Placeholder", *ink, probe->isSecondary(), ! c->isEnabled(), true });
            }
        }
        else if (auto* label = dynamic_cast<juce::Label*> (c))
        {
            const auto* tone = dynamic_cast<openui::render::ToneLabel*> (label);

            if (label->getText().isNotEmpty() && label->getWidth() > 2 && label->getHeight() > 2)
                out.push_back ({ label, label->getText(), "Label", label->findColour (juce::Label::textColourId),
                                 tone != nullptr && tone->isSecondary(), ! label->isEnabled(), false });
        }
        else if (auto* button = dynamic_cast<juce::TextButton*> (c))
        {
            if (button->getButtonText().isNotEmpty())
                out.push_back ({ button, button->getButtonText(), "TextButton",
                                 button->findColour (button->getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId),
                                 false, ! button->isEnabled(), false });
        }
        else if (auto* toggle = dynamic_cast<juce::ToggleButton*> (c))
        {
            if (toggle->getButtonText().isNotEmpty())
                out.push_back ({ toggle, toggle->getButtonText(), "ToggleButton", toggle->findColour (juce::ToggleButton::textColourId),
                                 false, ! toggle->isEnabled(), false });
        }

        for (auto* child : c->getChildren())
            ctCollect (child, root, out);
    }

    /** The middle of the four corner pixels just inside `area`, or an empty optional when it does not fit the image. */
    bool ctGround (const juce::Image& image, juce::Rectangle<int> area, juce::Colour& ground)
    {
        if (area.getWidth() < 3 || area.getHeight() < 3 || ! image.getBounds().contains (area))
            return false;

        std::array<juce::Colour, 4> corners { image.getPixelAt (area.getX() + 1, area.getY() + 1),
                                              image.getPixelAt (area.getRight() - 2, area.getY() + 1),
                                              image.getPixelAt (area.getX() + 1, area.getBottom() - 2),
                                              image.getPixelAt (area.getRight() - 2, area.getBottom() - 2) };
        std::sort (corners.begin(), corners.end(), [] (auto a, auto b) { return fmLuminance (a) < fmLuminance (b); });
        ground = corners[1].interpolatedWith (corners[2], 0.5f);   // the median of four: the two middle ones, averaged
        return true;
    }

    /** Task 0.2: faded text is a theme token (`secondaryInk`, `hint`), not a 60% wash, so it meets the body floor in every theme:
        4.5:1 in light and dark, 7:1 in high contrast. A disabled control keeps the readable minimum of 3:1 in every theme. */
    double ctFloorFor (const CtText& t, theme::Theme th)
    {
        if (t.disabled)
            return ctDisabled;

        return th == theme::Theme::highContrast ? ctHighContrast : ctBody;
    }

    const char* ctThemeName (theme::Theme th)
    {
        return th == theme::Theme::light ? "light" : th == theme::Theme::dark ? "dark" : "highContrast";
    }

    constexpr std::array<theme::Theme, 3> ctThemes { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast };

    /** Fix round 1: the count of pixels inside `area` that go from clearly ground to clearly ink, or back, between `a` and `b`.
        A pixel's place between ground (0) and ink (1) is its luminance rescaled; "clearly" is under 0.25 or over 0.75. A tint, an
        antialiased edge, a border that keeps its darkness, a hover or focus wash never crosses both bounds, so only a drawn shape
        (a check, a dot, a thicker border, an underline, a fill in ink) counts. */
    int ctShapeDifference (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area, juce::Colour ground, juce::Colour ink)
    {
        const auto lg = fmLuminance (ground), span = fmLuminance (ink) - lg;
        const auto place = [&] (juce::Colour c) { return (fmLuminance (c) - lg) / span; };
        area = area.getIntersection (a.getBounds()).getIntersection (b.getBounds());
        int different = 0;

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
            {
                const auto pa = place (a.getPixelAt (x, y)), pb = place (b.getPixelAt (x, y));

                if ((pa < 0.25 && pb > 0.75) || (pa > 0.75 && pb < 0.25))
                    ++different;
            }

        return different;
    }

    /** True when any pixel of `a` differs from `b` (or their sizes do). */
    bool ctDiffers (const juce::Image& a, const juce::Image& b)
    {
        if (a.getBounds() != b.getBounds())
            return true;

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return true;

        return false;
    }

    /** Every `T` under `c`, depth first, `c` included. */
    template <typename T>
    std::vector<T*> ctAll (juce::Component* c)
    {
        std::vector<T*> out;

        if (c == nullptr)
            return out;

        if (auto* t = dynamic_cast<T*> (c))
            out.push_back (t);

        for (auto* child : c->getChildren())
            for (auto* t : ctAll<T> (child))
                out.push_back (t);

        return out;
    }

    constexpr int ctShapeMinPixels = 12;   // a check, dot, underline or outline: a 2 px line at least 6 px long

    juce::Image ctSnapshot (render::Panel& panel)
    {
        panel.flushForTesting();
        return panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.0f);
    }
}

struct ContrastTests : juce::UnitTest
{
    ContrastTests() : juce::UnitTest ("Contrast", "render") {}

    void runTest() override
    {
        for (const auto th : ctThemes)
        {
            beginTest (juce::String ("everyBuiltSampleIsReadable: ") + ctThemeName (th));
            int measured = 0, samplesChecked = 0;

            for (const auto& sample : gallery::componentSamples())
            {
                if (sample.chunks.empty())
                    continue;

                juce::Image pendingShot;
                int pendingAsked = 0;

                // Image cards are measured in both states: the picture still pending (its dark placeholder ground) and decoded.
                for (const bool loaded : { false, true })
                {
                    if (loaded && ! sample.chunks.front().contains ("://"))
                        continue;   // no image URL in the sample: nothing to wait for

                    auto registry = fmRegistry();
                    FmTools tools;
                    render::Panel panel (registry, {}, tools);
                    // No network: a small PNG for every image URL, served after a delay so a picture never lands within one flush.
                    panel.setImageFetcher ([png = fmPng()] (const juce::URL&)
                    {
                        juce::Thread::sleep (ctFetchDelayMs);
                        return std::optional<juce::MemoryBlock> (png);
                    });
                    panel.setTheme (th);
                    panel.setSize (480, 3000);
                    panel.setVisible (true);
                    panel.push (sample.chunks.front());
                    panel.end();
                    panel.flushForTesting();

                    const int asked = panel.pendingImagesForTesting();

                    if (loaded && asked > 0)   // the picture decodes off the message thread: wait until every one has settled, never assume
                    {
                        const bool settled = fmWaitFor ([&] { return panel.pendingImagesForTesting() == 0; }, 5000);
                        expect (settled, juce::String (ctThemeName (th)) + " " + sample.title + ": " + juce::String (panel.pendingImagesForTesting()) + " of "
                                           + juce::String (asked) + " images never settled");
                        panel.flushForTesting();
                    }

                    const auto image = panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.0f);

                    if (! loaded)
                    {
                        pendingShot = image;
                        pendingAsked = asked;
                    }
                    else if (pendingAsked > 0)   // a picture is shown: the loaded snapshot is not the pending one
                    {
                        expect (ctDiffers (pendingShot, image), juce::String (ctThemeName (th)) + " " + sample.title + ": no picture is shown after the wait");
                    }

                    std::vector<CtText> texts;
                    ctCollect (&panel, &panel, texts);
                    double lowest = 1000.0;
                    int counted = 0;

                    for (const auto& t : texts)
                    {
                        juce::Colour ground;
                        const auto area = panel.getLocalArea (t.owner, t.owner->getLocalBounds());

                        if (t.ownGround)   // a fill under the text, rounded at the corners: sample inside the left padding, mid height
                        {
                            if (! image.getBounds().contains (area) || area.getWidth() < 8)
                                continue;

                            ground = image.getPixelAt (area.getX() + 4, area.getCentreY());
                        }
                        else if (! ctGround (image, area, ground))
                        {
                            continue;
                        }

                        ++counted;
                        const auto ratio = fmContrast (t.colour, ground);
                        const auto floor = ctFloorFor (t, th);
                        lowest = std::min (lowest, ratio);
                        expect (ratio >= floor, juce::String (ctThemeName (th)) + " " + sample.title + (loaded ? " (picture loaded)" : " (picture pending)") + ": " + t.kind + " \"" + t.text.substring (0, 30) + "\" is " + juce::String (ratio, 2)
                                                 + ":1 (needs " + juce::String (floor, 1) + ") text " + t.colour.toDisplayString (true)
                                                 + " on " + ground.toDisplayString (false));
                    }

                    measured += counted;
                    ++samplesChecked;
                    logMessage (juce::String ("contrast ") + ctThemeName (th) + " " + sample.title + (loaded ? " (picture loaded)" : " (picture pending)") + ": " + juce::String (counted) + " texts, lowest "
                                + (counted > 0 ? juce::String (lowest, 2) + ":1" : juce::String ("n/a")));
                }
            }

            expect (samplesChecked > 0 && measured > 0, "the sweep measured something");
            logMessage (juce::String ("contrast sweep ") + ctThemeName (th) + ": " + juce::String (samplesChecked) + " samples, " + juce::String (measured) + " texts");
        }

        // Task 0.2 (carried item 4 and the controller's ruling): selection never rests on colour alone. In high contrast, each
        // selectable component is drawn selected and unselected, both binarised at the midpoint between ground and ink, and the two
        // masks must differ: a check, dot, underline, fill or outline. A component that fails gets a shape change in EVERY theme.
        beginTest ("selectionHasAShapeChange: high contrast, Tabs, Chips, OptionCards, SwitchGroup, CheckBoxGroup, RadioGroup, CodeBlock");
        {
            struct SelCase
            {
                juce::String name, program, address;
                int clickButton = -1;   // the button to click (a descendant of `address`), or -1 for the Tabs case
            };

            const auto form = [] (const juce::String& field) { return "root = Form(\"f\", Buttons([]), [g])\ng = " + field + "\n"; };
            const std::vector<SelCase> cases {
                { "Tabs", "root = Stack([tabs])\ntabs = Tabs([a, b])\na = TabItem(\"a\", \"Alpha\", [ta])\nb = TabItem(\"b\", \"Beta\", [tb])\n"
                          "ta = TextContent(\"Body\")\ntb = TextContent(\"Body\")\n", "tabs", -1 },
                { "Chips", form ("Chips(\"g\", \"multiple\", [ChipItem(\"a\", \"Alpha\"), ChipItem(\"b\", \"Beta\")])"), "g", 0 },
                { "OptionCards", form ("OptionCards(\"g\", \"multiple\", [OptionCard(\"a\", \"A\"), OptionCard(\"b\", \"B\")])"), "g", 0 },
                { "SwitchGroup", form ("SwitchGroup(\"g\", [SwitchItem(\"Wifi\", \"\", \"wifi\"), SwitchItem(\"Bt\", \"\", \"bt\")])"), "g", 0 },
                { "CheckBoxGroup", form ("CheckBoxGroup(\"g\", [CheckBoxItem(\"A\", \"\", \"a\"), CheckBoxItem(\"B\", \"\", \"b\")])"), "g", 0 },
                { "RadioGroup", form ("RadioGroup(\"g\", [RadioItem(\"X\", \"\", \"x\"), RadioItem(\"Y\", \"\", \"y\")], \"x\")"), "g", 1 },
            };
            const auto& hc = theme::tokensFor (theme::Theme::highContrast);

            for (const auto& c : cases)
            {
                FmHarness h;
                h.panel.setTheme (theme::Theme::highContrast);
                h.load (c.program);
                juce::Component::unfocusAllComponents();
                const auto before = ctSnapshot (h.panel);
                juce::Rectangle<int> item;   // the clicked item, in panel coordinates

                if (c.clickButton < 0)
                {
                    auto* tabs = dynamic_cast<render::DisclosureView*> (h.at (c.address));
                    expect (tabs != nullptr, c.name + " is a DisclosureView");

                    if (tabs != nullptr)
                    {
                        if (auto* trigger = tabs->triggerButton (1))
                            item = h.panel.getLocalArea (trigger, trigger->getLocalBounds());

                        tabs->clickTrigger (1);
                    }
                }
                else
                {
                    std::vector<juce::Button*> buttons;

                    for (auto* b : ctAll<juce::Button> (h.at (c.address)))
                        if (b->isVisible() && b->getWidth() > 4)
                            buttons.push_back (b);

                    expect ((int) buttons.size() > c.clickButton, c.name + " has the items to click: " + juce::String ((int) buttons.size()));

                    if ((int) buttons.size() > c.clickButton)
                    {
                        auto* clicked = buttons[(size_t) c.clickButton];
                        item = h.panel.getLocalArea (clicked, clicked->getLocalBounds());
                        choicetest::chClick (h, clicked);
                    }
                }

                juce::Component::unfocusAllComponents();
                const auto after = ctSnapshot (h.panel);
                const auto different = ctShapeDifference (before, after, item, hc.panel, hc.ink);
                logMessage ("selection shape " + c.name + ": " + juce::String (different) + " px differ in the high-contrast masks");
                expect (different >= ctShapeMinPixels, c.name + ": selecting changes only colour in high contrast (" + juce::String (different) + " px differ)");
            }

            // CodeBlock: a selection is a 2 px outline as well as the fill (the fill is 1.38:1 against the display).
            FmHarness code;
            code.panel.setTheme (theme::Theme::highContrast);
            code.load ("root = CodeBlock(\"cpp\", \"int x = 1;\\nreturn x;\")\n");
            auto* editor = fmFind<juce::CodeEditorComponent> (code.at ("root"));
            expect (editor != nullptr, "a CodeBlock has an editor");

            if (editor != nullptr)
            {
                const auto before = ctSnapshot (code.panel);
                editor->selectAll();
                const auto after = ctSnapshot (code.panel);
                const auto area = code.panel.getLocalArea (editor, editor->getLocalBounds());
                const auto different = ctShapeDifference (before, after, area, hc.display, hc.codePlain);
                logMessage ("selection shape CodeBlock: " + juce::String (different) + " px differ in the high-contrast masks");
                expect (different >= ctShapeMinPixels, "CodeBlock: a selection changes only colour in high contrast (" + juce::String (different) + " px differ)");
            }
        }

        // Task 0.2: a focused Input and a focused Button wear a ring of at least 2 px, 4.5:1 against the ground beside it, in every theme.
        beginTest ("focusRingIs2pxAt4point5: a focused Input and Button, every theme");
        {
            for (const auto th : ctThemes)
            {
                FmHarness h (true);   // keyboard focus needs a window
                h.panel.setTheme (th);
                h.load ("root = Form(\"f\", Buttons([]), [e, b])\ne = Input(\"e\", \"Name\", \"text\")\nb = Button(\"Go\")\n");

                struct Target { juce::String name; juce::Component* c; };
                const std::vector<Target> targets { { "Input", fmFind<juce::TextEditor> (h.at ("e")) }, { "Button", fmFind<juce::TextButton> (h.at ("b")) } };

                for (const auto& t : targets)
                {
                    const auto where = juce::String (ctThemeName (th)) + " " + t.name;
                    expect (t.c != nullptr, where + " exists");

                    if (t.c == nullptr)
                        continue;

                    juce::Component::unfocusAllComponents();
                    fmPump();
                    const auto plain = ctSnapshot (h.panel);
                    t.c->grabKeyboardFocus();
                    fmPump();
                    expect (t.c->hasKeyboardFocus (false), where + " took the focus");
                    const auto focused = ctSnapshot (h.panel);

                    const auto box = h.panel.getLocalArea (t.c, t.c->getLocalBounds());
                    const int y = box.getCentreY(), x0 = box.getX();
                    const auto ring = focused.getPixelAt (x0, y);
                    int run = 0;

                    while (run < 8 && focused.getPixelAt (x0 + run, y) == ring)
                        ++run;

                    expect (plain.getPixelAt (x0, y) != ring, where + ": focusing changes the pixels at the edge");
                    expect (run >= 2, where + ": the ring is " + juce::String (run) + " px wide (needs 2)");
                    const auto ratio = fmContrast (ring, theme::tokensFor (th).panel);   // the panel's ground lies just outside the control
                    logMessage ("focus ring " + where + ": " + juce::String (run) + " px, " + juce::String (ratio, 2) + ":1");
                    expect (ratio >= 4.5, where + ": the ring is " + juce::String (ratio, 2) + ":1 against the ground (needs 4.5)");
                }

                juce::Component::unfocusAllComponents();
            }
        }

        beginTest ("aHostLookOnThePanelReachesTheTableHeader");
        {
            // Task 5 carry: the Table copies colours from findColour at construction, when it has no parent; a look set on
            // the Panel before load must reach it once it is attached (JUCE sends no lookAndFeelChanged for that).
            // Set-after-load is the other path, lookAndFeelChanged, and is covered by the next case.
            juce::LookAndFeel_V4 dark (juce::LookAndFeel_V4::getDarkColourScheme());   // not the default one's text: the default also has white text
            dark.setColour (juce::Label::textColourId, juce::Colours::red);
            FmHarness h;
            h.panel.setLookAndFeel (&dark);
            h.load ("root = Stack([tbl])\ntbl = Table([Col(\"A\", [\"x\", \"y\"])])\n");
            auto* t = dynamic_cast<render::TableView*> (h.at ("tbl"));
            expect (t != nullptr, "the table was built");

            if (t != nullptr)
                expect (t->headerTextColour() == dark.findColour (juce::Label::textColourId).withMultipliedAlpha (0.6f),   // the header's secondary alpha
                        "the header text is the host look's, not the default look's: " + t->headerTextColour().toDisplayString (true));

            h.panel.setLookAndFeel (nullptr);   // before `dark` goes away
        }

        beginTest ("aLookSetAfterLoadReachesTheTableHeaderAndBackAgain");
        {
            juce::LookAndFeel_V4 red (juce::LookAndFeel_V4::getDarkColourScheme());
            red.setColour (juce::Label::textColourId, juce::Colours::red);
            FmHarness h;
            h.load ("root = Stack([tbl])\ntbl = Table([Col(\"A\", [\"x\", \"y\"])])\n");
            auto* t = dynamic_cast<render::TableView*> (h.at ("tbl"));
            expect (t != nullptr, "the table was built");

            if (t != nullptr)
            {
                h.panel.setLookAndFeel (&red);
                expect (t->headerTextColour() == juce::Colours::red.withMultipliedAlpha (0.6f), "the new look reached the header");
                h.panel.setLookAndFeel (nullptr);   // JUCE falls back to the nearest ancestor with a look; none here has one, so the default
                const auto fallback = h.panel.getLookAndFeel().findColour (juce::Label::textColourId).withMultipliedAlpha (0.6f);
                expect (fallback != juce::Colours::red.withMultipliedAlpha (0.6f));
                expect (t->headerTextColour() == fallback, "back again: the header follows the fallback look");
                h.panel.setLookAndFeel (&red);
                expect (t->headerTextColour() == juce::Colours::red.withMultipliedAlpha (0.6f), "and to the red look a second time");
                h.panel.setLookAndFeel (nullptr);
            }

            h.panel.setLookAndFeel (nullptr);
        }

        beginTest ("aToneLabelKeepsItsAlphaThroughReparentingAndLookChanges");
        {
            juce::LookAndFeel_V4 a (juce::LookAndFeel_V4::getLightColourScheme()), b (juce::LookAndFeel_V4::getDarkColourScheme());
            juce::Component parentOne, parentTwo;
            render::ToneLabel label;
            label.setText ("x", juce::dontSendNotification);
            label.setTone (std::nullopt, 0.6f);
            parentOne.addAndMakeVisible (label);
            parentTwo.addAndMakeVisible (label);   // re-parented
            parentTwo.setLookAndFeel (&a);
            parentTwo.setLookAndFeel (&b);
            parentTwo.setLookAndFeel (&a);
            const auto alpha = label.findColour (juce::Label::textColourId).getFloatAlpha();
            expect (std::abs (alpha - 0.6f) <= 1.0f / 255.0f, "the alpha is 0.6, not compounded: " + juce::String (alpha, 4));
            expect (label.findColour (juce::Label::textColourId).withAlpha (1.0f) == a.findColour (juce::Label::textColourId).withAlpha (1.0f),
                    "the colour is the current look's");
            parentTwo.setLookAndFeel (nullptr);
        }
    }
};

static ContrastTests contrastTests;
