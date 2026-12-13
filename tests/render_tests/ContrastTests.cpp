#include "GalleryCatalog.h"
#include "FormTestHarness.h"
#include <openui_juce/components/ToneLabel.h>

using namespace openui;
using namespace openui::formtest;

// Task 5b (decision 008): the renderer is readable by default. Every sample of a built component is laid out at 480 px,
// snapshotted, and each visible piece of text is measured against the pixels just inside its own corners (WCAG 2).

namespace
{
    constexpr double ctBody = 4.5;
    constexpr double ctFaded = 3.0;   // the reference fades these on purpose; see ctFloorFor

    struct CtText
    {
        juce::Component* owner = nullptr;
        juce::String text, kind;
        juce::Colour colour;
        bool secondary = false;   // the reference fades it on purpose (ToneLabel::isSecondary, InkProbe::isSecondary), or it is disabled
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

        if (auto* probe = dynamic_cast<openui::render::InkProbe*> (c))
        {
            if (const auto ink = probe->paintedInk())
            {
                const auto* button = dynamic_cast<juce::Button*> (c);
                const auto* editor = dynamic_cast<juce::TextEditor*> (c);
                out.push_back ({ c, button != nullptr ? button->getButtonText() : editor != nullptr ? editor->getTextToShowWhenEmpty() : juce::String(),
                                 button != nullptr ? "Button" : "Placeholder", *ink, probe->isSecondary() || ! c->isEnabled(), true });
            }
        }
        else if (auto* label = dynamic_cast<juce::Label*> (c))
        {
            const auto* tone = dynamic_cast<openui::render::ToneLabel*> (label);

            if (label->getText().isNotEmpty() && label->getWidth() > 2 && label->getHeight() > 2)
                out.push_back ({ label, label->getText(), "Label", label->findColour (juce::Label::textColourId),
                                 (tone != nullptr && tone->isSecondary()) || ! label->isEnabled(), false });
        }
        else if (auto* button = dynamic_cast<juce::TextButton*> (c))
        {
            if (button->getButtonText().isNotEmpty())
                out.push_back ({ button, button->getButtonText(), "TextButton",
                                 button->findColour (button->getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId),
                                 ! button->isEnabled(), false });
        }
        else if (auto* toggle = dynamic_cast<juce::ToggleButton*> (c))
        {
            if (toggle->getButtonText().isNotEmpty())
                out.push_back ({ toggle, toggle->getButtonText(), "ToggleButton", toggle->findColour (juce::ToggleButton::textColourId),
                                 ! toggle->isEnabled(), false });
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

    /** 4.5:1 for body text; 3:1 only for text marked secondary by the component that paints it (the reference fades subtitles,
        descriptions, hints and placeholders on purpose: ToneLabel::isSecondary, InkProbe::isSecondary) and for disabled controls. */
    double ctFloorFor (const CtText& t)  { return t.secondary ? ctFaded : ctBody; }
}

struct ContrastTests : juce::UnitTest
{
    ContrastTests() : juce::UnitTest ("Contrast", "render") {}

    void runTest() override
    {
        beginTest ("everyBuiltSampleIsReadable");
        {
            const auto built = gallery::m4ComponentsBuiltSoFar();
            int measured = 0, samplesChecked = 0;

            for (const auto& sample : gallery::componentSamples())
            {
                if (sample.chunks.empty() || (! usesBuilt (sample.chunks.front(), built) && sample.title != "Form"))
                    continue;   // the Form sample carries Button and Input, built in Milestone 3

                auto registry = fmRegistry();
                FmTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setImageFetcher (fmCannedImages());   // no network: a small PNG for every image URL
                panel.setSize (480, 3000);
                panel.setVisible (true);
                panel.push (sample.chunks.front());
                panel.end();
                panel.flushForTesting();

                const auto image = panel.createComponentSnapshot (panel.getLocalBounds(), true, 1.0f);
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
                    const auto floor = ctFloorFor (t);
                    lowest = std::min (lowest, ratio);
                    expect (ratio >= floor, sample.title + ": " + t.kind + " \"" + t.text.substring (0, 30) + "\" is " + juce::String (ratio, 2)
                                             + ":1 (needs " + juce::String (floor, 1) + ") text " + t.colour.toDisplayString (true)
                                             + " on " + ground.toDisplayString (false));
                }

                measured += counted;
                ++samplesChecked;
                logMessage ("contrast " + sample.title + ": " + juce::String (counted) + " texts, lowest "
                            + (counted > 0 ? juce::String (lowest, 2) + ":1" : juce::String ("n/a")));
            }

            expect (samplesChecked > 0 && measured > 0, "the sweep measured something");
            logMessage ("contrast sweep: " + juce::String (samplesChecked) + " samples, " + juce::String (measured) + " texts");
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

    static bool usesBuilt (const juce::String& program, const juce::StringArray& built)
    {
        for (const auto& name : built)
        {
            const auto call = name + "(";

            for (int at = program.indexOf (call); at >= 0; at = program.indexOf (at + 1, call))
                if (at == 0 || ! juce::CharacterFunctions::isLetterOrDigit (program[at - 1]))
                    return true;
        }

        return false;
    }
};

static ContrastTests contrastTests;
