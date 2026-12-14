#include "../FormTestHarness.h"
#include <openui_juce/components/cards/CardBlockLayout.h>
#include <openui_juce/components/cards/Calendar.h>

using namespace openui;
using namespace openui::formtest;
using openui::render::cards::CardBlockView;
using openui::render::cards::CardItemView;

// ContextCardBlock, CompositeCardBlock and VisualCardBlock (Task 3.6, research sections 22 and 23), the Task 3.5 review's carried checks for the
// Composite Button path, and the Review Focus 4 and 5 checks. All offscreen: no test opens a desktop window; clicks go straight to the component.

namespace
{
    juce::String cfLong (int n = 200)  { return juce::String::repeatedString ("W", n); }

    CardItemView* cfItem (FmHarness& h, const juce::String& name)  { return dynamic_cast<CardItemView*> (h.at (name)); }

    juce::String cfContext (FmHarness& h, const juce::String& name)
    {
        auto* item = cfItem (h, name);
        return item != nullptr ? juce::JSON::toString (item->itemContext(), true) : juce::String ("(no item)");
    }

    void cfMouseUp (juce::Component& target, juce::Component& original)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::Point<float> at { 5.0f, 5.0f };
        target.mouseUp (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                          &target, &original, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
    }

    juce::Image cfRender (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    bool cfSameImage (const juce::Image& a, const juce::Image& b)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
            return false;

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return false;

        return true;
    }

    /** Every descendant with a negative size, and (when `inside`) every visible child that sticks out of its parent. */
    void cfAudit (juce::Component& parent, bool inside, juce::StringArray& problems)
    {
        for (auto* child : parent.getChildren())
        {
            if (child->getWidth() < 0 || child->getHeight() < 0)
                problems.add ("negative size: " + child->getName() + " " + child->getBounds().toString());

            if (inside && child->isVisible() && ! child->getBounds().isEmpty() && ! parent.getLocalBounds().expanded (1).contains (child->getBounds()))
                problems.add ("outside parent: " + juce::String (typeid (*child).name()) + " " + child->getBounds().toString()
                              + " in " + parent.getLocalBounds().toString());

            cfAudit (*child, inside, problems);
        }
    }

    juce::String cfContextProgram()
    {
        return "root = ContextCardBlock([c0, c1, c2, c3], \"grid\", true, @ToAssistant(\"pick\"))\n"
               "c0 = ContextCardItem(\"id0\", \"Alpha\", \"Body zero\")\n"
               "c1 = ContextCardItem(\"id1\", Tag(\"New\", null, \"sm\"), \"Body one\")\n"
               "c2 = ContextCardItem(\"id2\", \"\", \"Body two\")\n"
               "c3 = ContextCardItem(null, \"\", \"Body three\")\n";
    }

    juce::String cfCompositeProgram()
    {
        return "root = CompositeCardBlock([k0, k1, k2], \"grid\", true, @ToAssistant(\"pick\"))\n"
               "k0 = CompositeCardItem(\"id0\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"Plan\", \"Sub\"), [bodyText], {price: price, button: buy})\n"
               "bodyText = Text(\"text\", \"Body line\")\n"
               "price = BoldText(\"text\", \"$9\")\n"
               "buy = Button(\"Buy\", @ToAssistant(\"buy\"), \"primary\")\n"
               "k1 = CompositeCardItem(\"id1\", Text(\"text\", \"Header text\"))\n"
               "k2 = CompositeCardItem(null, Image(\"A picture\", \"https://example.test/p.png\"))\n";
    }

    juce::String cfVisualProgram()
    {
        return "root = VisualCardBlock([v0, v1], \"grid\", true, @ToAssistant(\"pick\"))\n"
               "v0 = VisualCardItem(BoldText(\"text\", \"Sunset\", \"golden hour\"), \"id0\", \"https://example.test/a.png\", Tag(\"Travel\", null, \"sm\"), \"A sunset\")\n"
               "v1 = VisualCardItem(BoldText(\"text\", \"Plain\"))\n";
    }
}

struct CardFamilyTests : juce::UnitTest
{
    CardFamilyTests() : juce::UnitTest ("CardFamily", "render") {}

    void runTest() override
    {
        beginTest ("contextLayoutAndLabels");
        {
            FmHarness h;
            h.load (cfContextProgram());
            auto* c0 = cfItem (h, "c0");
            auto* c1 = cfItem (h, "c1");
            auto* c2 = cfItem (h, "c2");
            auto* c3 = cfItem (h, "c3");
            expect (c0 != nullptr && c1 != nullptr && c2 != nullptr && c3 != nullptr, "four Context cards");

            if (c0 != nullptr && c1 != nullptr && c2 != nullptr && c3 != nullptr)
            {
                expect (c0->clickable() && c0->chevronShown(), "an action makes a card clickable, with a chevron");
                expectEquals (c0->actionLabel(), juce::String ("Alpha"));
                expectEquals (c1->actionLabel(), juce::String ("New"), "a Tag title labels with its text");
                expectEquals (c2->actionLabel(), juce::String ("id2"), "an empty title falls back to the id");
                expectEquals (c3->actionLabel(), juce::String ("Context card 4"), "then to the numbered label");
                expectEquals (cfContext (h, "c0"), juce::String (R"({"itemIndex": 0, "itemId": "id0", "itemTitle": "Alpha", "itemBody": "Body zero"})"));
                expectEquals (cfContext (h, "c1"), juce::String (R"({"itemIndex": 1, "itemId": "id1", "itemTitle": "New", "itemBody": "Body one"})"));

                auto* a = h.at ("c0");
                auto* none = h.at ("c2");
                const int withTitle = a->getPreferredHeight (280), without = none->getPreferredHeight (280);
                expectEquals (withTitle - without, 24 + 18, "a title adds its 24 px slot and the 18 px gap; an empty one renders no node");
                expectEquals (a->getPreferredHeight (280), a->getPreferredHeight (280));
            }

            if (auto* block = dynamic_cast<CardBlockView*> (h.at ("root")))
                expect (block->carouselMode() == false, "grid layout");
        }

        beginTest ("contextActionRuns");
        {
            FmHarness h;
            h.load (cfContextProgram());

            if (auto* c1 = h.at ("c1"))
            {
                cfMouseUp (*c1, *c1);
                fmPump (50);
                expectEquals ((int) h.events.size(), 1);

                if (h.events.size() == 1)
                    expectEquals (h.events[0].params["context"].toString(),
                                  juce::String (R"(Selected item: {"itemIndex":1,"itemId":"id1","itemTitle":"New","itemBody":"Body one"})"));
            }
        }

        beginTest ("contextBackgroundImage");
        {
            const auto program = [] (const juce::String& src)
            {
                return "root = ContextCardBlock([a])\n"
                       "a = ContextCardItem(\"id0\", \"Alpha\", \"Body zero\", null" + (src.isEmpty() ? juce::String (", null") : ", \"" + src + "\"") + ", \"A photo\")\n";
            };

            FmHarness plain, photo;
            photo.panel.setImageFetcher (fmCannedImages());
            plain.load (program ({}));
            photo.load (program ("https://example.test/a.png"));
            fmPump (200);

            auto* a = plain.at ("a");
            auto* b = photo.at ("a");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                a->setSize (280, a->getPreferredHeight (280));
                b->setSize (280, b->getPreferredHeight (280));
                expect (! cfSameImage (cfRender (*a), cfRender (*b)), "a decoded background image changes the card");
                expectEquals (cfContext (photo, "a"), juce::String (R"({"itemIndex": 0, "itemId": "id0", "itemTitle": "Alpha", "itemBody": "Body zero", "itemBgImageSrc": "https://example.test/a.png", "itemBgImageAlt": "A photo"})"));
            }
        }

        beginTest ("compositeLayoutAndLabels");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load (cfCompositeProgram());
            auto* k0 = h.at ("k0");
            auto* buy = h.at ("buy");
            auto* price = h.at ("price");
            auto* body = h.at ("bodyText");
            expect (k0 != nullptr && buy != nullptr && price != nullptr && body != nullptr, "the footer object's price and button mount (Ruling 10)");

            if (k0 != nullptr && buy != nullptr && price != nullptr && body != nullptr)
            {
                k0->setSize (320, k0->getPreferredHeight (320) + 80);   // a taller row: the footer stays at the bottom
                k0->resized();
                expect (price->getBottom() <= buy->getY(), "the price is above the button");
                expectEquals (buy->getBottom(), k0->getHeight() - 13, "the footer is pinned to the bottom (margin-top: auto)");
                expectEquals (buy->getWidth(), 320 - 26, "the button is full width");
                expectEquals (price->getWidth(), 320 - 26, "and so is the price");
                expect (body->getBottom() <= price->getY(), "the body is above the footer");

                FmHarness plain;
                plain.load ("root = Stack([t])\nt = Text(\"text\", \"Body line\")\n");
                expect (body->getPreferredHeight (300) < plain.at ("t")->getPreferredHeight (300), "Text in a composite body is xs (Ruling 10 of m5-rulings)");
            }

            expectEquals (cfItem (h, "k0")->actionLabel(), juce::String ("Plan"));
            expectEquals (cfItem (h, "k1")->actionLabel(), juce::String ("Header text"));
            expectEquals (cfItem (h, "k2")->actionLabel(), juce::String ("A picture"), "an Image header labels with its alt");
            expectEquals (cfContext (h, "k0"),
                          juce::String (R"({"itemIndex": 0, "itemId": "id0", "itemHeaderTitle": "Plan", "itemHeaderSubtitle": "Sub", "itemBodyCount": 1, "itemFooterPrice": "$9", "itemFooterButtonLabel": "Buy"})"));
            expectEquals (cfContext (h, "k2"), juce::String (R"({"itemIndex": 2, "itemId": null, "itemHeaderAlt": "A picture", "itemBodyCount": 0})"));
            expect (cfItem (h, "k0")->clickable() && ! cfItem (h, "k0")->chevronShown(), "a Composite card has no chevron");
        }

        // Carried from the Task 3.5 review (d): the real Button inside a card slot, through mountSlot and the normal mouse path, not a hand-built
        // juce::TextButton. JUCE hands a mouse-up to the deepest component that takes clicks; a deep listener (the card) then hears it with
        // originalComponent set to that component. There is no offscreen API for the whole dispatch, so the test hit-tests with getComponentAt, runs
        // the button's own click, and gives the card the mouse-up as that deep delivery.
        beginTest ("compositeButtonFiresOnlyItsOwnAction");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load (cfCompositeProgram());
            auto* k0 = h.at ("k0");
            auto* buy = h.at ("buy");
            expect (k0 != nullptr && buy != nullptr);

            if (k0 != nullptr && buy != nullptr)
            {
                k0->setSize (320, k0->getPreferredHeight (320));
                k0->resized();
                auto* face = fmFind<juce::Button> (buy);
                expect (face != nullptr, "the Button component holds a real juce::Button");

                if (face != nullptr)
                {
                    const auto where = k0->getLocalPoint (face, face->getLocalBounds().getCentre());
                    auto* hit = k0->getComponentAt (where);
                    expect (hit != nullptr && (hit == face || face->isParentOf (hit)), "the click lands on the button, not the card");

                    face->triggerClick();
                    fmPump (50);
                    expectEquals ((int) h.events.size(), 1, "the Button's own action ran");

                    if (h.events.size() == 1)
                        expectEquals (h.events[0].humanFriendlyMessage, juce::String ("buy"));

                    cfMouseUp (*k0, hit != nullptr ? *hit : *face);   // the card hears the mouse-up that began in the button
                    fmPump (50);
                    expectEquals ((int) h.events.size(), 1, "the card's own action did not run (Ruling 12: a divergence from the reference)");

                    cfMouseUp (*k0, *k0);
                    fmPump (50);
                    expectEquals ((int) h.events.size(), 2, "a click on the card still runs the card's action");
                }
            }
        }

        beginTest ("visualLayoutAndLabels");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load (cfVisualProgram());
            auto* v0 = h.at ("v0");
            auto* v1 = h.at ("v1");
            expect (v0 != nullptr && v1 != nullptr);

            if (v0 != nullptr && v1 != nullptr)
            {
                expectEquals (v0->getPreferredHeight (320), 280, "a Visual card is at least 280 px tall");
                expectEquals (v1->getPreferredHeight (320), 280);
                v0->setSize (320, 280);
                v0->resized();
                expectEquals (cfItem (h, "v0")->actionLabel(), juce::String ("Sunset"));
                expectEquals (cfItem (h, "v1")->actionLabel(), juce::String ("Plain"));
                expectEquals (cfContext (h, "v0"),
                              juce::String (R"({"itemIndex": 0, "itemId": "id0", "itemTag": "Travel", "itemBody": "Sunset", "itemBodySubtext": "golden hour", "itemBgImageSrc": "https://example.test/a.png", "itemBgImageAlt": "A sunset"})"));
                expectEquals (cfContext (h, "v1"), juce::String (R"({"itemIndex": 1, "itemId": null, "itemBody": "Plain"})"));

                int below = 0, tags = 0;

                for (auto* child : v0->getChildren())
                {
                    if (child->getBottom() == 280 - 12 - 8)  // the body: inside its panel, 12 px from the bottom edge
                        ++below;
                    else if (child->getX() == 12 && child->getY() >= 12 && child->getY() < 40)
                        ++tags;
                }

                expectEquals (below, 1, "the body sits in a panel pinned 12 px above the bottom");
                expectEquals (tags, 1, "the tag stands in the top row, 12 px from the left");
                expect (cfItem (h, "v0")->chevronShown(), "clickable cards show the chevron chip");
            }
        }

        // Review Focus 4 (Ruling 13). A Modal may sit in a CompositeCardItem body (the vendored schema accepts it, no diagnostic), and a DatePicker
        // reaches a Modal only through a Form and FormControl (its children list has no DatePicker). The Modal opens in the Panel's overlay host, the
        // date field inside it opens its calendar popover in that same host, and no desktop window appears. A Button directly in the card body is
        // the R9 drop: the schema's body list has no Button.
        beginTest ("datePickerInModalInCardBlock");
        {
            const auto windowsBefore = juce::Desktop::getInstance().getNumComponents();
            FmHarness h;
            h.load ("$show = false\n"
                    "root = Stack([opener, block])\n"
                    "opener = Button(\"Open\", Action([@Set($show, true)]))\n"
                    "block = CompositeCardBlock([k])\n"
                    "k = CompositeCardItem(\"k\", Text(\"text\", \"Header\"), [dlg])\n"
                    "dlg = Modal(\"Pick a day\", $show, [f])\n"
                    "f = Form(\"pick\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"When\", dp)\n"
                    "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n");
            expect (h.at ("k") != nullptr && h.at ("dlg") != nullptr, "the card and its Modal render");

            if (auto* opener = fmFind<juce::Button> (h.at ("opener")))
                opener->triggerClick();

            fmPump();
            h.panel.flushForTesting();
            auto* field = dynamic_cast<render::cards::DatePickerView*> (h.at ("dp"));
            expect (field != nullptr, "the DatePicker inside the open Modal exists");

            if (field != nullptr)
            {
                const juce::Point<float> at { 10.0f, 10.0f };
                const auto now = juce::Time::getCurrentTime();
                h.at ("dp")->mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                                    1.0f, 0.0f, 0.0f, 0.0f, 0.0f, h.at ("dp"), h.at ("dp"), now, at, now, 1, false));
                auto& overlay = h.panel.overlay();
                expect (field->isCalendarOpen() && overlay.isPopoverShowing(), "the calendar popover opens");
                expect (overlay.getNumChildComponents() >= 2 && overlay.popoverContent() != nullptr
                            && overlay.getIndexOfChildComponent (overlay.popoverContent()) >= 0, "in the overlay host, with the modal");
                expect (overlay.content() != nullptr && overlay.isShowing (*overlay.content()), "the modal is still open under it");
                overlay.hidePopover();
            }

            expectEquals (juce::Desktop::getInstance().getNumComponents(), windowsBefore, "no desktop window was created");
        }

        // Review Focus 5.
        beginTest ("longValuesAt320");
        {
            const auto w = cfLong();
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.panel.setSize (320, 6000);
            h.load ("root = Stack([snip, over, ctx, comp, vis, m1, m2], \"column\", \"m\")\n"
                    "snip = SnippetCardBlock([s], \"grid\", true, @ToAssistant(\"x\"))\n"
                    "s = SnippetCardItem(\"s\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"" + w + "\", \"" + w + "\"), Text(\"number\", \"" + w + "\"))\n"
                    "over = OverviewCardBlock([o], \"grid\", true, @ToAssistant(\"x\"))\n"
                    "o = OverviewCardItem(\"o\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"" + w + "\"), MetricIndicatorInline(\"" + w + "\", \"" + w + "\"))\n"
                    "ctx = ContextCardBlock([c], \"grid\", true, @ToAssistant(\"x\"))\n"
                    "c = ContextCardItem(\"c\", \"" + w + "\", \"" + w + "\")\n"
                    "comp = CompositeCardBlock([k], \"grid\", true, @ToAssistant(\"x\"))\n"
                    "k = CompositeCardItem(\"k\", Text(\"text\", \"" + w + "\"), [Text(\"text\", \"" + w + "\")], {price: BoldText(\"text\", \"" + w + "\"), button: Button(\"" + w + "\", @ToAssistant(\"b\"), \"primary\")})\n"
                    "vis = VisualCardBlock([v], \"grid\", true, @ToAssistant(\"x\"))\n"
                    "v = VisualCardItem(BoldText(\"text\", \"" + w + "\", \"" + w + "\"), \"v\", null, Tag(\"" + w + "\", null, \"sm\"))\n"
                    "m1 = MetricIndicatorInline(\"" + w + "\", \"" + w + "\", {direction: \"up\", value: 2})\n"
                    "m2 = MetricIndicatorWithStrikethrough(\"" + w + "\", \"" + w + "\", \"" + w + "\", {direction: \"down\", value: 2})\n");
            fmPump (100);
            juce::StringArray problems;
            cfAudit (h.panel, false, problems);

            for (const char* name : { "s", "o", "c", "k", "v", "m1", "m2" })
            {
                auto* item = h.at (name);
                expect (item != nullptr, juce::String (name) + " rendered");

                if (item != nullptr)
                {
                    expect (item->getWidth() <= 320, juce::String (name) + " is no wider than the panel");
                    cfAudit (*item, true, problems);
                }
            }

            for (const auto& p : problems)
                expect (false, p);
        }
    }
};

static CardFamilyTests cardFamilyTests;
