#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// Milestone 4 task 4: ListBlock, ListItem, EntityList, Steps, StepsItem (reference behaviour report sections 8, 9, 14).

namespace
{
    render::RowMarker* lsMarker (render::RenderedComponent* c)  { return dynamic_cast<render::RowMarker*> (c); }

    juce::String lsMarkerOf (FmHarness& h, const char* address)
    {
        auto* m = lsMarker (h.at (address));
        return m != nullptr ? m->markerText() : juce::String ("<none>");
    }

    /** A click on `c`: mouse up inside it, the way a person ends a click. */
    void lsClick (juce::Component& c)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Point<float> at { 10.0f, 10.0f };
        c.mouseUp (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                     &c, &c, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
    }

    std::vector<juce::Label*> lsLabels (juce::Component* c)
    {
        std::vector<juce::Label*> found;

        if (c != nullptr)
            for (auto* child : c->getChildren())
                if (auto* label = dynamic_cast<juce::Label*> (child))
                    found.push_back (label);

        return found;
    }

    int lsBlockHeight (const juce::String& size)
    {
        FmHarness h;
        h.load ("root = ListBlock([a, b, c], \"number\", \"" + size + "\")\na = ListItem(\"One\", \"first\")\n"
                "b = ListItem(\"Two\", \"second\")\nc = ListItem(\"Three\", \"third\")\n");
        return h.at ("root") != nullptr ? h.at ("root")->getPreferredHeight (400) : -1;
    }
}

struct ListTests : juce::UnitTest
{
    ListTests() : juce::UnitTest ("Lists", "render") {}

    void runTest() override
    {
        beginTest ("numberVariantNumbersItems");
        {
            FmHarness h;
            h.load ("root = ListBlock([a, b, c], \"number\")\na = ListItem(\"One\", \"first\")\nb = ListItem(\"Two\")\nc = ListItem(\"Three\")\n");
            expectEquals (lsMarkerOf (h, "a"), juce::String ("1"));
            expectEquals (lsMarkerOf (h, "b"), juce::String ("2"));
            expectEquals (lsMarkerOf (h, "c"), juce::String ("3"));
            auto *a = h.at ("a"), *b = h.at ("b"), *c = h.at ("c");

            if (a != nullptr && b != nullptr && c != nullptr)
                expect (a->getY() < b->getY() && b->getY() < c->getY(), "in source order, top to bottom");

            if (auto* m = lsMarker (a))
                expectEquals (m->markerBounds().getWidth(), 40, "a list with a subtitle has 40 px indicators for every item");

            if (auto* m = lsMarker (b))
                expectEquals (m->markerBounds().getWidth(), 40, "the item without a subtitle too");

            FmHarness plain;
            plain.load ("root = ListBlock([a])\na = ListItem(\"One\")\n");

            if (auto* m = lsMarker (plain.at ("a")))
                expectEquals (m->markerBounds().getWidth(), 24, "no subtitle anywhere: 24 px");
        }

        beginTest ("imageVariantShowsIndicator");
        {
            FmHarness h;
            h.load ("root = ListBlock([a], \"image\")\na = ListItem(\"Tower\", \"Paris\", { src: \"\", alt: \"The tower\" })\n");
            auto* m = lsMarker (h.at ("a"));
            expect (m != nullptr);

            if (m != nullptr)
            {
                expectEquals (m->markerText(), juce::String(), "the image variant shows no number");
                expectEquals (m->markerBounds().getWidth(), 40);
                expectEquals (m->markerBounds().getHeight(), 40);
            }

            expect (h.at ("a")->getPreferredHeight (400) >= 40);
        }

        beginTest ("smallIsShorter");
        {
            const auto normal = lsBlockHeight ("default"), small = lsBlockHeight ("small");
            expect (small > 0 && small < normal, "small " + juce::String (small) + " < default " + juce::String (normal));
        }

        beginTest ("listItemActionFires");
        {
            FmHarness item;
            item.load ("root = ListBlock([a])\na = ListItem(\"Go ahead\", null, null, \"Open\", @ToAssistant(\"the message\"))\n");
            FmHarness button;
            button.load ("root = Button(\"Go ahead\", @ToAssistant(\"the message\"))\n");
            auto *a = item.at ("a"), *b = button.at ("root");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                lsClick (*a);
                fmFind<juce::Button> (b)->triggerClick();
                fmPump (50);
                expectEquals ((int) item.events.size(), 1, "one event from the item");
                expectEquals ((int) button.events.size(), 1, "one event from the button");

                if (item.events.size() == 1 && button.events.size() == 1)
                {
                    expectEquals (item.events[0].type, button.events[0].type);
                    expectEquals (item.events[0].humanFriendlyMessage, button.events[0].humanFriendlyMessage);
                    expectEquals (item.events[0].formName, button.events[0].formName);
                }
            }

            FmHarness plain;
            plain.load ("root = ListBlock([a])\na = ListItem(\"No action\")\n");
            lsClick (*plain.at ("a"));
            expectEquals ((int) plain.events.size(), 0, "an item without an action is plain text");
            expect (plain.at ("a")->getPreferredHeight (400) < item.at ("a")->getPreferredHeight (400),
                    "a clickable row adds its padding and divider");
        }

        // m4-rulings.md Ruling 9: Enter and Space activate a ListItem that has an action, as a click does.
        beginTest ("listItemKeyboardActivates");
        {
            FmHarness item;
            item.load ("root = ListBlock([a])\na = ListItem(\"Go ahead\", null, null, \"Open\", @ToAssistant(\"the message\"))\n");
            auto* a = item.at ("a");
            expect (a != nullptr);

            if (a != nullptr)
            {
                expect (a->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "Enter is used");
                expect (a->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)), "Space is used");
                expect (! a->keyPressed (juce::KeyPress ('x')), "another key is not");
                fmPump (50);
                expectEquals ((int) item.events.size(), 2, "Enter and Space each sent the action");
            }

            FmHarness plain;
            plain.load ("root = ListBlock([a])\na = ListItem(\"No action\")\n");
            expect (! plain.at ("a")->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "an item without an action leaves Enter alone");
            fmPump (50);
            expectEquals ((int) plain.events.size(), 0);
        }

        beginTest ("entityListRowWithoutVariantRenders");
        {
            FmHarness h;
            h.load ("root = EntityList([{ left: \"Plan\", right: \"Team\" }], \"default\", { left: \"Metric\", right: \"Value\" })\n");
            auto* root = h.at ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                root->setSize (400, root->getPreferredHeight (400));
                juce::StringArray texts;

                for (auto* l : lsLabels (root))
                    texts.add (l->getText());

                expectEquals (texts.joinIntoString ("|"), juce::String ("Metric|Value|Plan|Team"), "a row and header written without rightVariant still render");
            }
        }

        beginTest ("entityListRows");
        {
            FmHarness h;
            h.load ("root = EntityList([r1, r2], \"default\", { left: \"Metric\", right: \"Value\", rightVariant: \"text\" }, { left: \"Total\", right: \"9\", rightVariant: \"number\" })\n"
                    "r1 = { left: \"Plan\", right: \"Team\", rightVariant: \"text\" }\nr2 = { left: \"Seats\", right: \"24\", rightVariant: \"number\" }\n");
            auto* root = h.at ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                root->setSize (400, root->getPreferredHeight (400));
                const auto labels = lsLabels (root);
                juce::StringArray texts;

                for (auto* l : labels)
                    texts.add (l->getText());

                expectEquals (texts.joinIntoString ("|"), juce::String ("Metric|Value|Plan|Team|Seats|24|Total|9"),
                              "header, rows and footer, left then right");

                if (labels.size() == 8)
                {
                    for (int i = 1; i < 8; i += 2)
                    {
                        expect (labels[(size_t) i]->getJustificationType().testFlags (juce::Justification::right), "the right cell is right-aligned");
                        expectEquals (labels[(size_t) i]->getRight(), 400, "and ends at the right edge");
                    }

                    expect (! labels[0]->getJustificationType().testFlags (juce::Justification::right));
                    expect (labels[2]->getY() > labels[0]->getY(), "rows go down");
                }
            }

            FmHarness small;
            small.load ("root = EntityList([r1], \"small\", { left: \"Metric\", right: \"Value\", rightVariant: \"text\" })\nr1 = { left: \"Plan\", right: \"Team\", rightVariant: \"text\" }\n");
            small.at ("root")->setSize (400, small.at ("root")->getPreferredHeight (400));
            expectEquals ((int) lsLabels (small.at ("root")).size(), 2, "size small ignores header and footer");

            FmHarness empty;
            empty.load ("root = EntityList()\n");
            expect (empty.at ("root") != nullptr && empty.at ("root")->getPreferredHeight (400) == 0, "no rows, no height");
        }

        beginTest ("stepsInOrder");
        {
            FmHarness h;
            h.load ("root = Steps([a, b, c])\na = StepsItem(\"First\", \"one\")\nb = StepsItem(\"Second\", \"two\")\nc = StepsItem(\"Third\", \"three\")\n");
            expectEquals (lsMarkerOf (h, "a"), juce::String ("1"));
            expectEquals (lsMarkerOf (h, "b"), juce::String ("2"));
            expectEquals (lsMarkerOf (h, "c"), juce::String ("3"));
            auto *a = h.at ("a"), *b = h.at ("b"), *c = h.at ("c");

            if (a != nullptr && b != nullptr && c != nullptr)
            {
                expect (a->getY() < b->getY() && b->getY() < c->getY());
                expectEquals (lsMarker (a)->markerBounds().getWidth(), 24, "a 24 px badge");
                expect (a->getPreferredHeight (400) > c->getPreferredHeight (400), "the last step has no connector gap below it");
            }
        }

        beginTest ("itemsStreamInWithoutRebuild");
        {
            const juce::String program = "root = ListBlock([a, b, c], \"number\")\na = ListItem(\"One\", \"first\")\n"
                                         "b = ListItem(\"Two\", \"second\")\nc = ListItem(\"Three\", \"third\")\n";
            FmHarness h;
            std::map<juce::String, render::RenderedComponent*> seen;
            int rebuilt = 0;

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();

                for (const char* name : { "a", "b", "c" })
                {
                    auto* now = h.at (name);

                    if (now == nullptr)
                        continue;

                    const auto found = seen.find (name);

                    if (found == seen.end())
                        seen[name] = now;
                    else if (found->second != now)
                        ++rebuilt;
                }
            }

            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (rebuilt, 0, "no ListItem was rebuilt while streaming");
            expectEquals ((int) seen.size(), 3);
            expectEquals (lsMarkerOf (h, "c"), juce::String ("3"));
        }

        // Ledger 57: Steps and EntityList stay put while they stream in one character at a time.
        beginTest ("stepsAndEntityListStreamInWithoutRebuild");
        {
            const juce::String program = "root = Stack([steps, ents])\n"
                                         "steps = Steps([a, b, c])\n"
                                         "a = StepsItem(\"First\", \"one\")\nb = StepsItem(\"Second\", \"two\")\nc = StepsItem(\"Third\", \"three\")\n"
                                         "ents = EntityList([r1, r2], \"default\", { left: \"Metric\", right: \"Value\" })\n"
                                         "r1 = { left: \"Plan\", right: \"Team\" }\nr2 = { left: \"Seats\", right: \"24\" }\n";
            FmHarness h;
            std::map<juce::String, render::RenderedComponent*> seen;
            int rebuilt = 0;

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();

                for (const char* name : { "steps", "a", "b", "c", "ents" })
                {
                    auto* now = h.at (name);

                    if (now == nullptr)
                        continue;

                    const auto found = seen.find (name);

                    if (found == seen.end())
                        seen[name] = now;
                    else if (found->second != now)
                        ++rebuilt;
                }
            }

            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (rebuilt, 0, "no Steps, StepsItem or EntityList was rebuilt while streaming");
            expectEquals ((int) seen.size(), 5);
            expectEquals (lsMarkerOf (h, "c"), juce::String ("3"));
            auto* ents = h.at ("ents");
            ents->setSize (400, ents->getPreferredHeight (400));
            juce::StringArray texts;

            for (auto* l : lsLabels (ents))
                texts.add (l->getText());

            expectEquals (texts.joinIntoString ("|"), juce::String ("Metric|Value|Plan|Team|Seats|24"), "every row arrived");
        }
    }
};

static ListTests listTests;
