#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4 task 3: Card, Callout, TextCallout, Tag, TagBlock, IconText (reference behaviour report sections 3 to 7).

namespace
{
    render::AccentColoured* cdAccent (render::RenderedComponent* c)   { return dynamic_cast<render::AccentColoured*> (c); }
    render::CalloutControl* cdCallout (render::RenderedComponent* c)  { return dynamic_cast<render::CalloutControl*> (c); }

    juce::Colour cdAccentOf (const juce::String& expression)
    {
        FmHarness h;
        h.load ("root = " + expression + "\n");
        auto* a = cdAccent (h.at ("root"));
        return a != nullptr ? a->accentColour() : juce::Colours::transparentBlack;
    }

    int cdTagHeight (const char* size)
    {
        FmHarness h;
        h.load ("root = Tag(\"x\", null, \"" + juce::String (size) + "\")\n");
        auto* root = h.at ("root");
        return root != nullptr ? root->getPreferredHeight (300) : -1;
    }

    juce::String cdTags (int count)
    {
        juce::StringArray names;

        for (int i = 0; i < count; ++i)
            names.add ("\"tag" + juce::String (i) + "\"");

        return "root = TagBlock([" + names.joinIntoString (", ") + "])\n";
    }

    int cdDifferingPixels (juce::Component& a, juce::Component& b)
    {
        const auto ia = a.createComponentSnapshot (a.getLocalBounds());
        const auto ib = b.createComponentSnapshot (b.getLocalBounds());

        if (ia.getWidth() != ib.getWidth() || ia.getHeight() != ib.getHeight())
            return -1;

        int different = 0;

        for (int y = 0; y < ia.getHeight(); ++y)
            for (int x = 0; x < ia.getWidth(); ++x)
                if (ia.getPixelAt (x, y) != ib.getPixelAt (x, y))
                    ++different;

        return different;
    }
}

struct CardTests : juce::UnitTest
{
    CardTests() : juce::UnitTest ("Cards", "render") {}

    void runTest() override
    {
        beginTest ("cardLaysOutChildren");
        {
            FmHarness h;
            h.load ("root = Card([a, b])\na = TextContent(\"First\")\nb = TextContent(\"Second\")\n");
            auto *root = h.at ("root"), *a = h.at ("a"), *b = h.at ("b");
            expect (root != nullptr && a != nullptr && b != nullptr);

            if (root != nullptr && a != nullptr && b != nullptr)
            {
                expect (b->getY() >= a->getBottom(), "the second child is below the first");
                expect (root->getPreferredHeight (400) >= a->getPreferredHeight (400) + b->getPreferredHeight (400),
                        "the card is as tall as both children");
                expect (a->getParentComponent() == root);
            }

            FmHarness sunk;
            sunk.load ("root = Card([a], \"sunk\")\na = TextContent(\"First\")\n");
            FmHarness plain;
            plain.load ("root = Card([a])\na = TextContent(\"First\")\n");

            if (sunk.at ("root") != nullptr && plain.at ("root") != nullptr)
                expect (sunk.at ("root")->getPreferredHeight (400) > plain.at ("root")->getPreferredHeight (400),
                        "the sunk variant pads its content");
        }

        beginTest ("calloutBoundDismisses");
        {
            FmHarness h;
            h.load ("$show = true\nroot = Callout(\"info\", \"Saved\", \"Done.\", $show)\n");
            auto* callout = cdCallout (h.at ("root"));
            expect (callout != nullptr);

            if (callout != nullptr)
            {
                expect (h.at ("root")->isVisible(), "visible at first");
                callout->setDismissDelayMs (50);
                fmPump (200);
                h.panel.flushForTesting();
                expect (! (bool) h.state ("$show"), "the dismissal wrote false to the binding");
                expect (! h.at ("root")->isVisible(), "the callout is hidden");
                expectEquals (h.at ("root")->getPreferredHeight (400), 0);
            }
        }

        // Ledger 45: an update from a re-parse neither restarts nor stops the countdown that began when it appeared.
        beginTest ("calloutReparseLeavesCountdownAlone");
        {
            FmHarness h;
            h.load ("$show = true\nroot = Callout(\"info\", \"Saved\", \"Done.\", $show)\n");
            auto* callout = cdCallout (h.at ("root"));
            expect (callout != nullptr);

            if (callout != nullptr)
            {
                callout->setDismissDelayMs (400);
                fmPump (250);
                h.patch ("root = Callout(\"info\", \"Saved again\", \"Done.\", $show)\n");   // a changed prop: update() runs
                h.panel.flushForTesting();
                expect ((bool) h.state ("$show"), "not dismissed yet");
                fmPump (300);   // 550 ms after it appeared, 300 ms after the re-parse
                h.panel.flushForTesting();
                expect (! (bool) h.state ("$show"), "dismissed on the first countdown, not one restarted by the re-parse");
            }
        }

        beginTest ("calloutUnboundStays");
        {
            FmHarness h;
            h.load ("root = Callout(\"info\", \"Note\", \"No binding.\")\n");
            auto* callout = cdCallout (h.at ("root"));
            expect (callout != nullptr);

            if (callout != nullptr)
            {
                callout->setDismissDelayMs (50);
                fmPump (200);
                h.panel.flushForTesting();
                expect (h.at ("root")->isVisible(), "still visible");
                expect (h.at ("root")->getPreferredHeight (400) > 0);
                expect (h.state ("$show").isVoid(), "nothing was written");
            }

            FmHarness hidden;
            hidden.load ("$off = false\nroot = Callout(\"info\", \"Note\", \"Bound, false.\", $off)\n");
            expect (! hidden.at ("root")->isVisible(), "a bound variable that is false hides the callout");
            expect (hidden.at ("root")->getPreferredHeight (400) == 0);
        }

        // Final review I2 and ledger 44: what renders nothing takes no Stack gap, told from the sizes the layout measures.
        beginTest ("hiddenCalloutAndEmptyStackTakeNoGap");
        {
            const juce::String pair = "a = TextContent(\"one\")\nb = TextContent(\"two\")\n";
            FmHarness with, empty, without;
            with.load ("$off = false\nroot = Stack([a, c, b])\nc = Callout(\"info\", \"Note\", \"Hidden.\", $off)\n" + pair);
            empty.load ("root = Stack([a, e, b])\ne = Stack([])\n" + pair);
            without.load ("root = Stack([a, b])\n" + pair);

            for (auto* h : { &with, &empty })
            {
                expectEquals (h->at ("root")->getPreferredHeight (400), without.at ("root")->getPreferredHeight (400), "same height");
                expectEquals (h->at ("b")->getBounds().toString(), without.at ("b")->getBounds().toString(), "b in the same place");
            }

            FmHarness row, rowAlone;
            row.load ("$off = false\nroot = Stack([a, c], \"row\")\na = Button(\"one\")\nc = Callout(\"info\", \"Note\", \"Hidden.\", $off)\n");
            rowAlone.load ("root = Stack([a], \"row\")\na = Button(\"one\")\n");
            expectEquals (row.at ("root")->getPreferredWidth (400), rowAlone.at ("root")->getPreferredWidth (400), "a row adds no gap either");
        }

        beginTest ("calloutHoldsWhileStatementOpen");
        {
            FmHarness h;
            h.panel.push ("$show = true\nroot = Callout(\"info\", \"Saved\", \"Done.\", $show");
            h.panel.flushForTesting();
            auto* callout = cdCallout (h.at ("root"));
            expect (callout != nullptr);

            if (callout != nullptr)
            {
                callout->setDismissDelayMs (50);
                fmPump (200);
                h.panel.flushForTesting();
                expect ((bool) h.state ("$show"), "no write while the statement is open");

                h.panel.push (")\n");
                h.panel.flushForTesting();
                fmPump (100);
                h.panel.flushForTesting();
                expect (! (bool) h.state ("$show"), "written once the statement closed");
            }
        }

        beginTest ("calloutErrorIsNotWarning");
        {
            const auto error = cdAccentOf ("Callout(\"error\", \"Failed\", \"Nope.\")");
            const auto warning = cdAccentOf ("Callout(\"warning\", \"Careful\", \"Hmm.\")");
            expect (error != warning, "design 6.1: error has its own colour");
            expect (error != juce::Colours::transparentBlack);

            juce::Array<juce::uint32> seen;

            for (const char* v : { "info", "warning", "error", "success", "neutral" })
                seen.addIfNotAlreadyThere (cdAccentOf ("Callout(\"" + juce::String (v) + "\", \"T\", \"D\")").getARGB());

            expectEquals (seen.size(), 5, "five callout variants, five colours");

            juce::Array<juce::uint32> text;

            for (const char* v : { "neutral", "info", "warning", "success", "danger" })
                text.addIfNotAlreadyThere (cdAccentOf ("TextCallout(\"" + juce::String (v) + "\", \"T\", \"D\")").getARGB());

            expectEquals (text.size(), 5, "five text-callout variants, five colours");
        }

        // Ledger 43: the title takes the tone's ink for every variant, the neutral one too.
        beginTest ("calloutTitleTakesTheToneInk");
        {
            const auto titleColour = [] (const char* variant)
            {
                FmHarness h;
                h.load ("root = Callout(\"" + juce::String (variant) + "\", \"Title\", \"Body\")\n");

                for (auto* child : h.at ("root")->getChildren())
                    if (auto* label = dynamic_cast<juce::Label*> (child); label != nullptr && label->getText() == "Title")
                        return label->findColour (juce::Label::textColourId).getARGB();

                return (juce::uint32) 0;
            };

            const auto& tokens = theme::tokensFor (theme::Theme::light);   // the tokens are the source of truth (Ruling 9)
            expectEquals ((juce::int64) titleColour ("neutral"), (juce::int64) tokens.neutral.ink.getARGB(), "neutral: its ink");
            expectEquals ((juce::int64) titleColour ("info"), (juce::int64) tokens.info.ink.getARGB(), "info: its ink");
        }

        beginTest ("tagVariantsDiffer");
        {
            juce::Array<juce::uint32> seen;

            for (const char* v : { "neutral", "info", "success", "warning", "danger" })
                seen.addIfNotAlreadyThere (cdAccentOf ("Tag(\"x\", null, \"md\", \"" + juce::String (v) + "\")").getARGB());

            expectEquals (seen.size(), 5);
            const auto sm = cdTagHeight ("sm"), md = cdTagHeight ("md"), lg = cdTagHeight ("lg");
            expect (sm < md && md < lg, "sm < md < lg");
            expectEquals (sm, 24);
            expectEquals (md, 32);
            expectEquals (lg, 36);

            FmHarness h;
            h.load ("root = Tag(\"x\")\n");
            expectEquals (h.at ("root")->getPreferredHeight (300), 32, "the default size is md");
        }

        beginTest ("tagBlockWraps");
        {
            FmHarness h;
            h.load (cdTags (12));
            auto* root = h.at ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                const auto narrow = root->getPreferredHeight (200), wide = root->getPreferredHeight (1000);
                expect (narrow > wide, "narrow: " + juce::String (narrow) + " wide: " + juce::String (wide));
                expect (wide >= 32, "at least one row of md tags");
            }

        }

        beginTest ("iconTextUsesIconSet");
        {
            FmHarness known, unknown, sized, mid;
            known.load ("root = IconText(Icon(\"star\"), \"neutral\", \"m\", \"Revenue\", \"Month to date\")\n");
            unknown.load ("root = IconText(Icon(\"no-such-icon\"), \"neutral\", \"m\", \"Revenue\", \"Month to date\")\n");
            sized.load ("root = IconText(Icon(\"star\"), \"neutral\", \"xl\", \"Revenue\", \"Month to date\")\n");
            mid.load ("root = IconText(Icon(\"star\"), \"neutral\", \"xs\", \"Revenue\", \"Month to date\")\n");
            auto *k = known.at ("root"), *u = unknown.at ("root"), *s = sized.at ("root"), *m = mid.at ("root");
            expect (k != nullptr && u != nullptr && s != nullptr && m != nullptr);

            if (k != nullptr && u != nullptr && s != nullptr && m != nullptr)
            {
                expectEquals (u->getPreferredHeight (400), k->getPreferredHeight (400), "an unknown icon lays out the same");
                expect (cdDifferingPixels (*k, *u) > 0, "the known icon is drawn, the unknown one is not");
                expectEquals (cdDifferingPixels (*s, *m), 0, "iconSize is accepted and ignored");
                expectEquals (s->getPreferredHeight (400), m->getPreferredHeight (400));
                expect (k->getPreferredHeight (400) >= 36, "the icon box is 36 px");
            }

            // The subtitle's fade must not compound over repeated updates (one per streamed character).
            FmHarness again;
            again.load ("root = IconText(Icon(\"star\"), \"neutral\", \"m\", \"Revenue\", \"Month to date\")\n");
            auto subtitleAlpha = [&]
            {
                juce::Array<juce::Label*> labels;
                std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                {
                    for (auto* child : c.getChildren())
                    {
                        if (auto* l = dynamic_cast<juce::Label*> (child))
                            labels.add (l);

                        walk (*child);
                    }
                };
                walk (*again.at ("root"));
                return labels.size() == 2 ? labels[1]->findColour (juce::Label::textColourId).getAlpha() : -1;
            };
            const auto first = (int) subtitleAlpha();

            for (int i = 0; i < 25; ++i)
            {
                again.patch ("root = IconText(Icon(\"star\"), \"neutral\", \"m\", \"Revenue\", \"Month " + juce::String (i) + "\")\n");   // a changed prop, so update() runs
                again.panel.flushForTesting();
            }

            expect (first > 0 && std::abs ((int) subtitleAlpha() - first) <= 1, "subtitle alpha stays put over 25 updates");

            FmHarness vertical;
            vertical.load ("root = IconText(Icon(\"star\"), \"neutral\", \"m\", \"Visitors\", \"2024\", false, \"vertical\")\n");
            expect (vertical.at ("root")->getPreferredHeight (400) > known.at ("root")->getPreferredHeight (400),
                    "vertical stacks the text under the icon");
        }
    }
};

static CardTests cardTests;
