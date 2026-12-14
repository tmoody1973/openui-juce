#include "../FormTestHarness.h"
#include <openui_juce/components/cards/CardBlockLayout.h>

using namespace openui;
using namespace openui::formtest;
using openui::render::cards::CardBlockView;
using openui::render::cards::CardItemView;

// CardBlockLayout, SnippetCardBlock and OverviewCardBlock (Task 3.5, research sections 18 to 21, 24 and 25). All offscreen: no test
// opens a window; keys and clicks are sent straight to the component.

namespace
{
    juce::String cbItemsList (int count)
    {
        juce::StringArray names;

        for (int i = 0; i < count; ++i)
            names.add ("c" + juce::String (i));

        return "[" + names.joinIntoString (", ") + "]";
    }

    juce::String cbIcon (int i)
    {
        return "IconText(Icon(\"star\"), \"neutral\", \"m\", \"Title" + juce::String (i) + "\", \"Sub" + juce::String (i) + "\")";
    }

    /** SnippetCardBlock(items, layout, responsive, action, gap) with `count` cards c0..; each card has the id idN. */
    juce::String cbSnippet (int count, const juce::String& action = "null", const juce::String& responsive = "true",
                            const juce::String& gap = "null", const juce::String& layout = "\"grid\"")
    {
        juce::String text = "root = SnippetCardBlock(" + cbItemsList (count) + ", " + layout + ", " + responsive + ", " + action + ", " + gap + ")\n";

        for (int i = 0; i < count; ++i)
            text << "c" << i << " = SnippetCardItem(\"id" << i << "\", " << cbIcon (i) << ", Text(\"number\", \"" << (10 + i) << "\"))\n";

        return text;
    }

    juce::String cbOverview (int count, const juce::String& layout = "\"grid\"", const juce::String& responsive = "true",
                             const juce::String& action = "null", const juce::String& gap = "null")
    {
        juce::String text = "root = OverviewCardBlock(" + cbItemsList (count) + ", " + layout + ", " + responsive + ", " + action + ", " + gap + ")\n";

        for (int i = 0; i < count; ++i)
            text << "c" << i << " = OverviewCardItem(\"id" << i << "\", " << cbIcon (i)
                 << ", MetricIndicatorInline(\"" << (100 + i) << "\", \"vs last\", {direction: \"up\", value: 2}))\n";

        return text;
    }

    CardBlockView* cbBlock (FmHarness& h)  { return dynamic_cast<CardBlockView*> (h.at ("root")); }
    CardItemView* cbItem (FmHarness& h, int i)  { return dynamic_cast<CardItemView*> (h.at ("c" + juce::String (i))); }

    /** Puts the block at `width` whatever the window is: the layout reads the block's own width. */
    void cbSetWidth (FmHarness& h, int width)
    {
        if (auto* root = h.at ("root"))
            root->setSize (width, 4000);
    }

    juce::String cbRows (const std::vector<int>& rows)
    {
        juce::StringArray parts;

        for (auto r : rows)
            parts.add (juce::String (r));

        return "[" + parts.joinIntoString (",") + "]";
    }

    /** The test's own mouse-up on `target` as if it came from `original` (a child) or the card itself. */
    void cbMouseUp (juce::Component& target, juce::Component& original, bool dragged = false)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Point<float> at { 10.0f, 10.0f };
        target.mouseUp (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                          &target, &original, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, dragged));
    }

    juce::Image cbRender (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    bool cbSameImage (const juce::Image& a, const juce::Image& b)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
            return false;

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return false;

        return true;
    }

    juce::var cbObject (std::initializer_list<std::pair<const char*, juce::var>> pairs)
    {
        auto* o = new juce::DynamicObject();

        for (auto& p : pairs)
            o->setProperty (juce::Identifier (p.first), p.second);

        return juce::var (o);
    }

    juce::var cbPlan (const juce::String& step, std::initializer_list<juce::var> list)
    {
        auto* a = new lang::ActionValue();
        lang::ActionStep s;
        s.action = step;
        for (const auto& v : list)
            s.args.add (v);

        a->steps.push_back (std::move (s));
        return juce::var (a);
    }
}

struct CardBlockTests : juce::UnitTest
{
    CardBlockTests() : juce::UnitTest ("CardBlock", "render") {}

    void runTest() override
    {
        using render::cards::rowConfiguration;

        // Research 24 getRowConfiguration. n = 1 is [1] for every maxPerRow (the formula for n % 3 == 1 would count -1 rows of 3, Ruling 9);
        // n = 2 with 3 per row is [2] (the n % 3 == 2 branch with no rows of 3 to insert into, Ruling 9).
        beginTest ("rowConfigurationVectors");
        {
            const std::vector<std::vector<int>> two {
                {}, { 1 }, { 2 }, { 2, 1 }, { 2, 2 }, { 2, 2, 1 }, { 2, 2, 2 }, { 2, 2, 2, 1 }, { 2, 2, 2, 2 }, { 2, 2, 2, 2, 1 }, { 2, 2, 2, 2, 2 } };
            const std::vector<std::vector<int>> three {
                {}, { 1 }, { 2 }, { 3 }, { 2, 2 }, { 3, 2 }, { 3, 3 }, { 3, 2, 2 }, { 3, 2, 3 }, { 3, 3, 3 }, { 3, 3, 2, 2 } };

            for (int n = 0; n <= 10; ++n)
            {
                expectEquals (cbRows (rowConfiguration (n, 2)), cbRows (two[(size_t) n]), "2 per row, n = " + juce::String (n));
                expectEquals (cbRows (rowConfiguration (n, 3)), cbRows (three[(size_t) n]), "3 per row, n = " + juce::String (n));
            }

            expectEquals (cbRows (rowConfiguration (-3, 3)), juce::String ("[]"), "a negative count has no rows");
            expectEquals (cbRows (rowConfiguration (1, 3)), juce::String ("[1]"), "ruling: one card is one row of one");
            expectEquals (cbRows (rowConfiguration (2, 3)), juce::String ("[2]"), "ruling: two cards are one row of two");

            for (int n = 1; n <= 40; ++n)
                for (int per : { 2, 3 })
                {
                    int total = 0;

                    for (auto r : rowConfiguration (n, per))
                    {
                        total += r;
                        expect (r >= 1 && r <= per, "a row holds 1 to maxPerRow cards");
                    }

                    expectEquals (total, n, "the rows hold every card exactly once");
                }
        }

        // The columns follow the block's own width, not the window's (research 24: container queries).
        beginTest ("breakpointsUseOwnWidth");
        {
            FmHarness h;
            h.load (cbOverview (5));
            auto* block = cbBlock (h);
            expect (block != nullptr);

            if (block != nullptr)
            {
                cbSetWidth (h, 800);
                expectEquals (cbRows (block->rowsNow()), juce::String ("[3,2]"), "800 wide keeps the row configuration");
                cbSetWidth (h, 768);
                expectEquals (cbRows (block->rowsNow()), juce::String ("[3,2]"), "768 is not under 768");
                cbSetWidth (h, 767);
                expectEquals (cbRows (block->rowsNow()), juce::String ("[2,2,1]"), "under 768: two columns");
                cbSetWidth (h, 480);
                expectEquals (cbRows (block->rowsNow()), juce::String ("[2,2,1]"), "480 is not under 480");
                cbSetWidth (h, 479);
                expectEquals (cbRows (block->rowsNow()), juce::String ("[1,1,1,1,1]"), "under 480: one column");

                cbSetWidth (h, 600);
                const auto bounds = block->itemBounds();
                expectEquals ((int) bounds.size(), 5);

                if (bounds.size() == 5)
                {
                    expectEquals (bounds[0].getWidth(), (600 - 12) / 2, "two equal columns with the 12 px gap");
                    expectEquals (bounds[1].getX(), bounds[0].getRight() + 12, "gap between columns");
                    expectEquals (bounds[2].getY(), bounds[0].getBottom() + 12, "gap between rows");
                    expectEquals (bounds[4].getWidth(), 600, "an odd last card spans both columns");
                    expectEquals (bounds[0].getHeight(), bounds[1].getHeight(), "cards in a row share a height");
                }
            }

            FmHarness fixed;
            fixed.load (cbOverview (5, "\"grid\"", "false"));
            cbSetWidth (fixed, 300);
            expectEquals (cbRows (cbBlock (fixed)->rowsNow()), juce::String ("[3,2]"), "responsive false keeps the rows at any width");

            FmHarness window;   // a wide window does not matter: the block is narrow
            window.load (cbOverview (4));
            window.panel.setSize (1200, 800);
            cbSetWidth (window, 400);
            expectEquals (cbRows (cbBlock (window)->rowsNow()), juce::String ("[1,1,1,1]"), "the block's width decides, not the panel's");
        }

        beginTest ("gapPropParsing");
        {
            const std::pair<const char*, int> cases[] = { { "null", 12 }, { "20", 20 }, { "\"8px\"", 8 }, { "\"1rem\"", 16 }, { "\"2em\"", 32 },
                                                          { "\"nonsense\"", 12 }, { "0", 0 } };

            for (auto& c : cases)
            {
                FmHarness h;
                h.load (cbSnippet (2, "null", "true", c.first));
                expectEquals (cbBlock (h)->gapPixels(), c.second, juce::String ("gap ") + c.first);
            }
        }

        beginTest ("carouselFadeOnOverflow");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));
            auto* block = cbBlock (h);
            expect (block != nullptr && block->carouselMode(), "layout carousel is a carousel");

            if (block != nullptr)
            {
                cbSetWidth (h, 400);   // under 30 rem: 12.5 rem items
                auto bounds = block->itemBounds();
                expectEquals ((int) bounds.size(), 6);

                if (bounds.size() == 6)
                {
                    expectEquals (bounds[0].getWidth(), 200, "12.5 rem under 480 px");
                    expectEquals (bounds[1].getX() - bounds[0].getRight(), 12, "the gap sits between slides");
                }

                expectEquals (block->stripWidth(), 6 * 200 + 5 * 12);
                expect (! block->fadeLeft(), "nothing scrolled: no fade on the left");
                expect (block->fadeRight(), "more to the right: fade on the right");

                block->setScrollX (100);
                expect (block->fadeLeft() && block->fadeRight(), "mid-strip fades both edges");

                block->setScrollX (100000);
                expect (block->fadeLeft() && ! block->fadeRight(), "at the end only the left edge fades");

                cbSetWidth (h, 600);
                bounds = block->itemBounds();

                if (bounds.size() == 6)
                    expectEquals (bounds[0].getWidth(), 240, "15 rem from 480 px up");

                cbSetWidth (h, 5000);
                expect (! block->fadeLeft() && ! block->fadeRight(), "no overflow, no fade");
            }

            FmHarness fixedWidth;
            fixedWidth.load (cbOverview (6, "\"carousel\"", "false"));
            cbSetWidth (fixedWidth, 400);
            expectEquals (cbBlock (fixedWidth)->itemBounds()[0].getWidth(), 240, "responsive false keeps the wide slide");

            FmHarness snippet;   // Snippet allows grid only
            snippet.load (cbSnippet (4, "null", "true", "null", "\"carousel\""));

            if (auto* sb = cbBlock (snippet))
                expect (! sb->carouselMode(), "a Snippet block never scrolls sideways");
        }

        // Research 25.
        beginTest ("withItemContextCases");
        {
            using render::cards::withItemContext;
            const auto context = cbObject ({ { "itemIndex", 1 }, { "itemId", juce::var() }, { "itemTitle", "A" } });

            const auto none = withItemContext (juce::var(), context);
            expectEquals (none["type"].toString(), juce::String ("continue_conversation"), "no action: continue the conversation");
            expectEquals ((int) none["params"]["itemIndex"], 1);
            expectEquals (none["params"]["itemTitle"].toString(), juce::String ("A"));
            expect (! none["params"].getDynamicObject()->hasProperty ("itemId"), "an undefined key is dropped");

            const juce::String selected = "Selected item: {\"itemIndex\":1,\"itemTitle\":\"A\"}";

            const auto fresh = cbPlan ("ToAssistant", { "msg" });
            const auto withFresh = withItemContext (fresh, context);
            const auto* plan = lang::asAction (withFresh);
            expect (plan != nullptr && lang::asAction (fresh) != plan, "a plan comes back as a copy");

            if (plan != nullptr)
            {
                expectEquals (plan->steps[0].args.size(), 2, "the context becomes the second argument");
                expectEquals (plan->steps[0].args[1].toString(), selected);
            }

            expectEquals (lang::asAction (fresh)->steps[0].args.size(), 1, "the original is not changed");

            const auto joined = withItemContext (cbPlan ("ToAssistant", { "msg", "base" }), context);
            expectEquals (lang::asAction (joined)->steps[0].args[1].toString(), "base\n" + selected, "newline-joined to a string context");

            const auto asObject = withItemContext (cbPlan ("ToAssistant", { "msg", cbObject ({ { "a", 1 } }) }), context);
            expectEquals (lang::asAction (asObject)->steps[0].args[1].toString(), "{\"a\":1}\n" + selected, "an object context is stringified first");

            const auto set = cbPlan ("Set", { "$x", 3 });
            const auto afterSet = withItemContext (set, context);
            expectEquals (lang::asAction (afterSet)->steps[0].args.size(), 2, "other steps are untouched");
            expectEquals (lang::asAction (afterSet)->steps[0].args[0].toString(), juce::String ("$x"));

            const auto onlyUndefined = cbObject ({ { "itemId", juce::var() } });
            expect (lang::asAction (withItemContext (fresh, onlyUndefined)) == lang::asAction (fresh), "an empty context leaves the plan as it was");
            expect (lang::asAction (withItemContext (fresh, cbObject ({}))) == lang::asAction (fresh), "an empty object too");

            const auto legacy = cbObject ({ { "type", "open_url" }, { "url", "https://example.test" }, { "params", cbObject ({ { "a", 1 }, { "keep", "k" } }) },
                                            { "context", "c" } });
            const auto merged = withItemContext (legacy, cbObject ({ { "a", 2 }, { "b", 3 } }));
            expectEquals (merged["type"].toString(), juce::String ("open_url"));
            expectEquals ((int) merged["params"]["a"], 2, "the item context wins a clash");
            expectEquals ((int) merged["params"]["b"], 3);
            expectEquals (merged["params"]["keep"].toString(), juce::String ("k"));
            expectEquals (merged["params"]["url"].toString(), juce::String ("https://example.test"));
            expectEquals (merged["params"]["context"].toString(), juce::String ("c"));

            const auto bare = withItemContext (cbObject ({ { "context", "" } }), cbObject ({ { "a", 2 } }));
            expectEquals (bare["type"].toString(), juce::String ("continue_conversation"), "a legacy object with no type continues the conversation");
            expect (! bare["params"].getDynamicObject()->hasProperty ("context"), "an empty context string is not copied");
        }

        beginTest ("clickableOnlyWithActionAndNotStreaming");
        {
            FmHarness plain;
            plain.load (cbSnippet (2));
            auto* a = cbItem (plain, 0);
            expect (a != nullptr);

            if (a != nullptr)
            {
                expect (! a->clickable() && ! a->chevronShown(), "no action: a plain card");
                expect (! a->activate(), "and nothing to run");
                expect (! plain.at ("c0")->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "Enter is left alone");
                expect (! plain.at ("c0")->getWantsKeyboardFocus(), "and the card is not a tab stop");
            }

            const auto program = cbSnippet (2, "@ToAssistant(\"pick\")");
            FmHarness live;
            live.panel.push (program);   // the reply is still arriving
            live.panel.flushForTesting();
            auto* streaming = cbItem (live, 0);
            expect (streaming != nullptr);

            if (streaming != nullptr)
            {
                expect (! streaming->clickable() && ! streaming->chevronShown(), "streaming: static cards");
                expect (! streaming->activate());
                expect (! live.at ("c0")->getWantsKeyboardFocus());
            }

            live.panel.end();
            live.panel.flushForTesting();

            if (auto* done = cbItem (live, 0))
            {
                expect (done->clickable() && ! done->chevronShown(), "the stream ended: clickable; the rhs stands where the chevron would");
                expect (live.at ("c0")->getWantsKeyboardFocus(), "and a tab stop");
            }

            fmPump (30);
            expectEquals ((int) live.events.size(), 0, "nothing ran before a click");

            FmHarness bare;   // no rhs: the chevron takes its place when clickable
            bare.load ("root = SnippetCardBlock([c0], \"grid\", true, @ToAssistant(\"pick\"))\n"
                       "c0 = SnippetCardItem(\"x\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"Alone\"))\n");

            if (auto* c = cbItem (bare, 0))
                expect (c->clickable() && c->chevronShown(), "no rhs: a chevron");
        }

        beginTest ("actionArrivesByPatch");
        {
            FmHarness h;
            h.load (cbSnippet (3));
            auto* before = h.at ("c1");
            expect (before != nullptr && ! cbItem (h, 1)->clickable());
            h.patch ("root = SnippetCardBlock([c0, c1, c2], \"grid\", true, @ToAssistant(\"later\"), null)\n");
            expect (h.at ("c1") == before, "the same live card");
            expect (cbItem (h, 1)->clickable(), "the action reached it");
        }

        beginTest ("keyboardActivation");
        {
            FmHarness snippet;
            snippet.load (cbSnippet (3, "@ToAssistant(\"pick\")"));
            auto* b = snippet.at ("c1");
            expect (b != nullptr);

            if (b != nullptr)
            {
                expect (b->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "Enter is used");
                expect (b->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)), "Space is used");
                expect (! b->keyPressed (juce::KeyPress ('x')), "another key is not");
                fmPump (50);
                expectEquals ((int) snippet.events.size(), 2, "Enter and Space each ran the action");

                if (snippet.events.size() == 2)
                {
                    const auto& e = snippet.events[0];
                    expectEquals (e.type, juce::String ("continue_conversation"));
                    expectEquals (e.humanFriendlyMessage, juce::String ("pick"));
                    expectEquals (e.params["context"].toString(),
                                  juce::String ("Selected item: {\"itemIndex\":1,\"itemId\":\"id1\",\"itemTitle\":\"Title1\","
                                                "\"itemSubtitle\":\"Sub1\",\"itemValue\":\"11\"}"));
                }

                expectEquals (cbItem (snippet, 1)->actionLabel(), juce::String ("Title1"), "the label is the lhs title");
            }

            FmHarness overview;
            overview.load (cbOverview (3, "\"grid\"", "true", "@ToAssistant(\"open\")"));

            if (auto* c = overview.at ("c2"))
            {
                expect (c->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
                fmPump (50);
                expectEquals ((int) overview.events.size(), 1);

                if (overview.events.size() == 1)
                    expectEquals (overview.events[0].params["context"].toString(),
                                  juce::String ("Selected item: {\"itemIndex\":2,\"itemId\":\"id2\",\"itemTitle\":\"Title2\","
                                                "\"itemSubtitle\":\"Sub2\",\"itemMetricValue\":\"102\"}"));
            }

            FmHarness mouse;
            mouse.load (cbSnippet (2, "@ToAssistant(\"pick\")"));

            if (auto* a = mouse.at ("c0"))
            {
                cbMouseUp (*a, *a);
                fmPump (50);
                expectEquals ((int) mouse.events.size(), 1, "a click runs it too");
            }
        }

        beginTest ("actionLabelFallbacks");
        {
            FmHarness h;   // a number is not a string: neither title nor value counts (getStringProp), so the id is the label
            h.load ("root = OverviewCardBlock([a, b], \"grid\", true, @ToAssistant(\"open\"))\n"
                    "a = OverviewCardItem(\"keep\", Text(\"number\", 5))\n"
                    "b = OverviewCardItem(null, Text(\"number\", 6))\n");

            if (auto* a = dynamic_cast<CardItemView*> (h.at ("a")))
                expectEquals (a->actionLabel(), juce::String ("keep"), "no title: the id");

            if (auto* b = dynamic_cast<CardItemView*> (h.at ("b")))
                expectEquals (b->actionLabel(), juce::String ("Overview card 2"), "no title or id: the numbered label");

            FmHarness s;
            s.load (cbSnippet (2, "@ToAssistant(\"x\")"));
            expectEquals (cbItem (s, 1)->itemContext()["itemIndex"].toString(), juce::String ("1"));
        }

        beginTest ("innerButtonFiresOnlyItsOwnAction");
        {
            FmHarness h;
            h.load (cbSnippet (2, "@ToAssistant(\"card\")"));
            auto* card = h.at ("c0");
            expect (card != nullptr);

            if (card != nullptr)
            {
                int fired = 0;
                juce::TextButton inner ("inner");
                inner.onClick = [&fired] { ++fired; };
                card->addAndMakeVisible (inner);
                inner.setBounds (0, 0, 40, 20);

                inner.triggerClick();
                fmPump (50);
                expectEquals (fired, 1, "the button ran its own action");
                expectEquals ((int) h.events.size(), 0, "and the card did not");

                cbMouseUp (*card, inner);   // the click as the card hears it from the button inside it
                fmPump (50);
                expectEquals ((int) h.events.size(), 0, "a mouse-up that began in the button is the button's");

                cbMouseUp (*card, *card);
                fmPump (50);
                expectEquals ((int) h.events.size(), 1, "a click on the card itself still runs the card's action");
                expectEquals (fired, 1);
            }
        }

        // Task 0.5 (Ruling 10): the rhs of a Snippet card is rendered with size xs, whatever the model wrote.
        beginTest ("snippetRhsIsXs");
        {
            FmHarness h;
            h.load ("root = Stack([block, plainXs, plainLg])\n"
                    "block = SnippetCardBlock([a, b])\n"
                    "a = SnippetCardItem(null, IconText(Icon(\"star\"), \"neutral\", \"m\", \"Alpha\"), rhs)\n"
                    "b = SnippetCardItem(null, IconText(Icon(\"star\"), \"neutral\", \"m\", \"Beta\"), Text(\"number\", \"1\", null, null, \"lg\"))\n"
                    "rhs = Text(\"number\", \"4,200\")\n"
                    "plainXs = Text(\"number\", \"4,200\", null, null, \"xs\")\n"
                    "plainLg = Text(\"number\", \"4,200\", null, null, \"lg\")\n");
            auto* rhs = h.at ("rhs");
            auto* xs = h.at ("plainXs");
            auto* lg = h.at ("plainLg");
            expect (rhs != nullptr && xs != nullptr && lg != nullptr);

            if (rhs != nullptr && xs != nullptr && lg != nullptr)
            {
                expect (xs->getPreferredHeight (300) < lg->getPreferredHeight (300), "xs is smaller than lg (the premise)");
                expectEquals (rhs->getPreferredHeight (300), xs->getPreferredHeight (300), "an rhs with no size is xs in a Snippet card");
            }

            // The rhs the model wrote as "lg" is forced to xs as well.
            FmHarness forced;
            forced.load ("root = Stack([block, rhsLg, plainXs])\n"
                         "block = SnippetCardBlock([a])\n"
                         "a = SnippetCardItem(null, IconText(Icon(\"star\"), \"neutral\", \"m\", \"Beta\"), rhsLg)\n"
                         "rhsLg = Text(\"number\", \"4,200\", null, null, \"lg\")\n"
                         "plainXs = Text(\"number\", \"4,200\", null, null, \"xs\")\n");
            auto* lgInCard = forced.at ("rhsLg");
            auto* xsAlone = forced.at ("plainXs");
            expect (lgInCard != nullptr && xsAlone != nullptr);

            if (lgInCard != nullptr && xsAlone != nullptr)
                expectEquals (lgInCard->getPreferredHeight (300), xsAlone->getPreferredHeight (300), "an rhs written as lg is xs inside the card");
        }

        // R10: a card keeps its identity through a re-parse.
        beginTest ("cardsKeepIdentity");
        {
            FmHarness h;
            h.load (cbSnippet (3));
            auto* first = h.at ("c0");
            auto* second = h.at ("c1");
            h.patch ("root = SnippetCardBlock([c0, c1, c2], \"grid\", true, null, 20)\n");
            expect (h.at ("c0") == first && h.at ("c1") == second, "the same live cards after a re-parse");
            expectEquals (cbBlock (h)->gapPixels(), 20);
        }

        // Review round 1: the strip must scroll for a person, not only through setScrollX.
        beginTest ("stripScrollsByWheel");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));
            cbSetWidth (h, 400);
            auto* block = cbBlock (h);
            auto* viewport = fmFind<juce::Viewport> (h.at ("root"));
            expect (block != nullptr && viewport != nullptr);

            if (block != nullptr && viewport != nullptr)
            {
                juce::MouseWheelDetails wheel;
                wheel.deltaX = -1.0f;
                wheel.deltaY = 0.0f;
                wheel.isReversed = false;
                wheel.isSmooth = false;
                wheel.isInertial = false;
                auto source = juce::Desktop::getInstance().getMainMouseSource();
                const juce::Point<float> at { 10.0f, 10.0f };
                viewport->mouseWheelMove (juce::MouseEvent (source, at, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, viewport, viewport,
                                                            juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false), wheel);
                expect (block->scrollX() > 0, "a wheel or trackpad move scrolls the strip, scroll " + juce::String (block->scrollX()));
                expect (viewport->getScrollOnDragMode() == juce::Viewport::ScrollOnDragMode::all, "a drag scrolls it too");
            }
        }

        beginTest ("tabbedCardScrollsIntoView");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));
            cbSetWidth (h, 400);
            auto* block = cbBlock (h);
            block->scrollItemIntoView (5);
            const auto last = block->itemBounds()[5];
            expect (block->scrollX() <= last.getX() && last.getRight() <= block->scrollX() + 400, "the last card is in view");
            block->scrollItemIntoView (0);
            expectEquals (block->scrollX(), 0, "and the first scrolls back");
        }

        // Task 3.5 review: JUCE reports a mouse-click focus change through the same callback as a Tab, and scrolling then moved a half-visible
        // card out from under the pointer, so the click that caused it was dropped. Only Tab (the keyboard) scrolls.
        beginTest ("scrollIntoViewOnlyForKeyboardFocus");   // not for a mouse click; Tab and a direct move both scroll
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));
            cbSetWidth (h, 400);
            auto* block = cbBlock (h);
            auto* last = h.at ("c5");
            expect (block != nullptr && last != nullptr);

            if (block != nullptr && last != nullptr)
            {
                block->setScrollX (0);
                block->focusMovedTo (last, juce::Component::focusChangedByMouseClick);
                expectEquals (block->scrollX(), 0, "a click on a card leaves the strip where it is");

                block->focusMovedTo (last, juce::Component::focusChangedDirectly);
                const auto bounds = block->itemBounds()[5];
                expect (block->scrollX() > 0 && bounds.getRight() <= block->scrollX() + 400,
                        "a direct focus move (a screen reader) scrolls the card into view (m5-rulings-cards.md Ruling 14)");

                block->setScrollX (0);
                block->focusMovedTo (last, juce::Component::focusChangedByTabKey);
                expect (block->scrollX() > 0 && bounds.getRight() <= block->scrollX() + 400, "Tab scrolls the card into view");

                block->focusMovedTo (nullptr, juce::Component::focusChangedByTabKey);   // focus left the block: nothing to do, no crash
                expect (block->scrollX() > 0);
            }
        }

        // Task 3.5 review: a drag (the strip scrolls on drag) must not run the card's action; a click without one does.
        beginTest ("dragOnAStripCardIsNotAClick");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\"", "true", "@ToAssistant(\"open\")"));
            cbSetWidth (h, 400);

            if (auto* card = h.at ("c1"))
            {
                cbMouseUp (*card, *card, true);
                fmPump (50);
                expectEquals ((int) h.events.size(), 0, "a drag does not run the action");

                cbMouseUp (*card, *card, false);
                fmPump (50);
                expectEquals ((int) h.events.size(), 1, "a click without a drag does");
            }
            else
            {
                expect (false, "card c1 exists");
            }
        }

        beginTest ("stripScrollSurvivesReparse");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));
            cbSetWidth (h, 400);
            cbBlock (h)->setScrollX (150);
            h.patch ("root = OverviewCardBlock([c0, c1, c2, c3, c4, c5], \"carousel\", true, null, 12)\n");
            expectEquals (cbBlock (h)->scrollX(), 150, "the position is kept through a re-parse");
        }

        beginTest ("fadeIsPainted");
        {
            FmHarness h;
            h.load (cbOverview (6, "\"carousel\""));

            if (auto* root = h.at ("root"))
                root->setSize (400, 200);

            auto* block = cbBlock (h);
            auto* root = h.at ("root");
            expect (block != nullptr && root != nullptr);

            if (block != nullptr && root != nullptr)
            {
                // The 4 px above the cards is empty, so only a fade paints there.
                auto alphaAt = [&] (int x) { return cbRender (*root).getPixelAt (x, 1).getAlpha(); };

                block->setScrollX (0);
                expectEquals ((int) alphaAt (1), 0, "no fade at the left edge at the start");
                expect (alphaAt (398) > 128, "a fade is painted at the right edge");

                block->setScrollX (100000);
                expect (alphaAt (1) > 128, "a fade is painted at the left edge at the end");
                expectEquals ((int) alphaAt (398), 0, "no fade at the right edge at the end");
            }
        }

        beginTest ("focusRingFollowsFocus");
        {
            FmHarness h;
            h.load (cbSnippet (2, "@ToAssistant(\"pick\")"));
            auto* card = h.at ("c0");
            expect (card != nullptr);

            if (card != nullptr)
            {
                const auto before = cbRender (*card);
                card->focusGained (juce::Component::focusChangedDirectly);
                const auto during = cbRender (*card);
                expect (! cbSameImage (before, during), "the ring is painted once the card has focus");
                card->focusLost (juce::Component::focusChangedDirectly);
                expect (cbSameImage (before, cbRender (*card)), "and gone when it loses focus");
            }
        }
    }
};

static CardBlockTests cardBlockTests;
