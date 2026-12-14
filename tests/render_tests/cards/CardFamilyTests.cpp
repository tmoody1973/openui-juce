#include "../FormTestHarness.h"
#include <openui_juce/components/cards/CardBlockLayout.h>
#include <openui_juce/components/cards/Calendar.h>
#include <openui_juce/components/markdown/MdView.h>

using namespace openui;
using namespace openui::formtest;
using openui::render::cards::CardBlockView;
using openui::render::cards::CardItemView;
using openui::render::markdown::MdTextView;

// ContextCardBlock, CompositeCardBlock and VisualCardBlock (Task 3.6, research sections 22 and 23), the Task 3.5 review's carried checks for the
// Composite Button path, and the Review Focus 4 and 5 checks, the Ruling 11 look values and the keyed footer path. All offscreen: no test opens a desktop window; clicks go straight to the component.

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

    bool cfNear (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) <= 2 && std::abs (a.getGreen() - b.getGreen()) <= 2
            && std::abs (a.getBlue() - b.getBlue()) <= 2 && std::abs (a.getAlpha() - b.getAlpha()) <= 2;
    }

    /** The pixel `x` px in from the left edge, halfway down, of `item` laid out at `width`. */
    juce::Colour cfProbe (juce::Component* item, int width, int x = 5, int y = -1)
    {
        auto* r = dynamic_cast<render::RenderedComponent*> (item);

        if (r == nullptr)
            return {};

        r->setSize (width, r->getPreferredHeight (width));
        return cfRender (*r).getPixelAt (x, y < 0 ? r->getHeight() / 2 : y);
    }

    juce::Label* cfFindLabel (juce::Component* c, const juce::String& text)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText() == text)
            return l;

        for (auto* child : c->getChildren())
            if (auto* l = cfFindLabel (child, text))
                return l;

        return nullptr;
    }

    bool cfHasDiag (FmHarness& h, const juce::String& code, const juce::String& component, const juce::String& path)
    {
        for (const auto& d : h.panel.diagnostics())
            if (d.code == code && d.component == component && d.path == path)
                return true;

        return false;
    }

    juce::String cfTail (bool clickable)  { return clickable ? ", \"grid\", true, @ToAssistant(\"x\"))\n" : ")\n"; }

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
            }

            if (auto* block = dynamic_cast<CardBlockView*> (h.at ("root")))
                expect (block->carouselMode() == false, "grid layout");
        }

        // Merge 2: the body of a ContextCard is inline Markdown (Task 2.4's InlineMarkdown profile); the title stays plain.
        beginTest ("contextCardBodyIsInlineMarkdown");
        {
            FmHarness h;
            h.load ("root = ContextCardBlock([c0], \"grid\", true, @ToAssistant(\"pick\"))\n"
                    "c0 = ContextCardItem(\"id0\", \"T **x**\", \"a **b** [go](https://x.test/a) c\")\n");
            auto* card = h.at ("c0");
            auto* md = fmFind<MdTextView> (card);
            expect (card != nullptr && md != nullptr, "the body holds a markdown view");

            if (card != nullptr && md != nullptr)
            {
                card->setSize (320, card->getPreferredHeight (320));
                card->resized();
                expectEquals (md->plainText(), juce::String ("a b go c"), "the markup is consumed: bold and a link, no asterisks or brackets");
                expectEquals (md->linkCount(), 1, "one link");

                bool titleIsPlain = false;

                for (auto* child : card->getChildren())
                    if (auto* label = dynamic_cast<juce::Label*> (child))
                        if (label->getText() == "T **x**")
                            titleIsPlain = fmFind<MdTextView> (label) == nullptr;

                expect (titleIsPlain, "the title is the plain text it was written as");

                // A click on plain body text reaches the card (the view takes a click only over a link) and runs its action once.
                const auto plain = card->getLocalPoint (md, juce::Point<int> (2, 2));
                expect (card->getComponentAt (plain) == card, "a click on plain body text lands on the card");
                cfMouseUp (*card, *card);
                fmPump (50);
                expectEquals ((int) h.events.size(), 1, "the card's action ran once");

                if (h.events.size() == 1)
                    expectEquals (h.events[0].humanFriendlyMessage, juce::String ("pick"));

                // A click on the link lands on the view, and the card's action does not run for it.
                h.events.clear();
                const auto onLink = card->getLocalPoint (md, md->linkBounds (0).getCentre().toInt());
                expect (card->getComponentAt (onLink) == md, "a click on the link lands on the markdown view, not the card");
                expect (md->clickLink (0), "the link click ran");
                fmPump (50);
                expectEquals ((int) h.events.size(), 1, "one event");

                if (h.events.size() == 1)
                    expectEquals (h.events[0].type, juce::String ("open_url"), "the link's own action, not the card's");
            }
        }

        beginTest ("contextCardBodyViewSurvivesReparse");
        {
            FmHarness h;
            h.load ("root = ContextCardBlock([c0], \"grid\", true, @ToAssistant(\"pick\"))\n"
                    "c0 = ContextCardItem(\"id0\", \"T\", \"one **b**\")\n");
            auto* before = fmFind<MdTextView> (h.at ("c0"));
            expect (before != nullptr);
            h.patch ("c0 = ContextCardItem(\"id0\", \"T\", \"two *i* [go](https://x.test/b)\")\n");
            auto* after = fmFind<MdTextView> (h.at ("c0"));
            expect (after == before, "the same markdown view after a re-parse");

            if (after != nullptr)
            {
                expectEquals (after->plainText(), juce::String ("two i go"), "with the new text");
                expectEquals (after->linkCount(), 1);
            }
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
            expect (k0 != nullptr && buy != nullptr && price != nullptr && body != nullptr, "the footer object's price and button mount (m5-rulings-cards.md Ruling 10)");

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
                expect (body->getPreferredHeight (300) < plain.at ("t")->getPreferredHeight (300), "Text in a composite body is xs (m5-rulings.md Ruling 10, the card slots)");
            }

            expectEquals (cfItem (h, "k0")->actionLabel(), juce::String ("Plan"));
            expectEquals (cfItem (h, "k1")->actionLabel(), juce::String ("Header text"));
            expectEquals (cfItem (h, "k2")->actionLabel(), juce::String ("A picture"), "an Image header labels with its alt");
            expectEquals (cfContext (h, "k0"),
                          juce::String (R"({"itemIndex": 0, "itemId": "id0", "itemHeaderTitle": "Plan", "itemHeaderSubtitle": "Sub", "itemBodyCount": 1, "itemFooterPrice": "$9", "itemFooterButtonLabel": "Buy"})"));
            expectEquals (cfContext (h, "k2"), juce::String (R"({"itemIndex": 2, "itemId": null, "itemHeaderAlt": "A picture", "itemBodyCount": 0})"));
            expect (cfItem (h, "k0")->clickable() && ! cfItem (h, "k0")->chevronShown(), "a Composite card has no chevron");
        }

        // Carried from the Task 3.5 review (d): the real Button inside a card slot (mounted through mountSlot), not a hand-built juce::TextButton.
        // In real JUCE dispatch the Button takes the mouse-up and the card never hears it, which is why Ruling 12 holds. The test shows that with
        // getComponentAt (the hit lands on the Button), runs the Button's own click, and then exercises the defensive guard in CardItemBase::mouseUp
        // by handing the card a mouse-up whose originalComponent is the Button (there is no offscreen API for the whole dispatch).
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

                    cfMouseUp (*k0, hit != nullptr ? *hit : *face);   // the guard: a mouse-up that began in the Button never runs the card's action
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

        // Spec 8.4 (spec/language.md): a slot whose every option is a $ref to a component accepts any component; only data there is a type-mismatch.
        // CompositeCardItem.body lists charts nobody registered on this branch, so the registry export lists them in `x-unregistered-components`
        // and the slot is still component-only (m5-rulings-cards.md Ruling 13). A statically written Modal is therefore kept, not dropped.
        beginTest ("datePickerInModalInCardBlock");
        {
            const auto windowsBefore = juce::Desktop::getInstance().getNumComponents();
            FmHarness h;
            h.load ("root = CompositeCardBlock([k0, k1])\n"
                    "k0 = CompositeCardItem(\"k0\", Text(\"text\", \"Header\"), [Text(\"text\", \"kept\"), dlg])\n"
                    "dlg = Modal(\"Pick a day\", false, [f])\n"
                    "f = Form(\"pick\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"When\", dp)\n"
                    "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n"
                    "k1 = CompositeCardItem(\"k1\", Text(\"text\", \"Other\"))\n");
            expect (! cfHasDiag (h, "type-mismatch", "CompositeCardItem", "/body/1"), "a component in a component-only slot is accepted (spec 8.4)");
            expect (h.at ("dlg") != nullptr && h.at ("dp") != nullptr, "the Modal and the DatePicker inside it mount");
            expect (h.at ("k0") != nullptr && h.at ("k1") != nullptr, "both cards render");
            expect (cfFindLabel (h.at ("k0"), "kept") != nullptr && cfFindLabel (h.at ("k0"), "Header") != nullptr, "the rest of the card renders");
            expectEquals (juce::Desktop::getInstance().getNumComponents(), windowsBefore, "no desktop window was created");
        }

        beginTest ("buttonInCompositeBodyIsAccepted");
        {
            FmHarness h;
            h.load ("root = CompositeCardBlock([k0, k1])\n"
                    "k0 = CompositeCardItem(\"k0\", Text(\"text\", \"Header\"), [Text(\"text\", \"kept\"), btn])\n"
                    "btn = Button(\"Go\", @ToAssistant(\"x\"))\n"
                    "k1 = CompositeCardItem(\"k1\", Text(\"text\", \"Other\"))\n");
            expect (! cfHasDiag (h, "type-mismatch", "CompositeCardItem", "/body/1"), "a Button in the body is a component, so it is accepted");
            expect (h.at ("btn") != nullptr && cfFindLabel (h.at ("k0"), "kept") != nullptr, "both body children mount");
        }

        beginTest ("dataInAComponentOnlySlotIsDropped");
        {
            FmHarness h;
            h.load ("root = CompositeCardBlock([k0, k1])\n"
                    "k0 = CompositeCardItem(\"k0\", Text(\"text\", \"Header\"), [Text(\"text\", \"kept\"), \"data\"])\n"
                    "k1 = CompositeCardItem(\"k1\", Text(\"text\", \"Other\"))\n");
            expect (cfHasDiag (h, "type-mismatch", "CompositeCardItem", "/body/1"), "a string in a component-only slot is a type-mismatch (spec 8.4)");
            expect (cfFindLabel (h.at ("k0"), "kept") != nullptr, "the rest renders");
        }

        // Found by the Gallery sweep after the spec 8.4 fix: a Carousel's children are a list of slides, each a list of components, and the
        // component-only check treated a slide (an array) as a non-component.
        beginTest ("carouselSlidesStayAcceptedInAComponentOnlySlot");
        {
            FmHarness h;
            h.load ("root = Carousel([[Text(\"text\", \"a\")], [Text(\"text\", \"b\"), Text(\"text\", \"c\")]])\n");
            expect (h.panel.diagnostics().empty(), "slides of components: no diagnostic");

            FmHarness bad;
            bad.load ("root = Carousel([[Text(\"text\", \"a\"), \"just a string\"]])\n");
            expect (! bad.panel.diagnostics().empty(), "a string inside a slide is still data in a component-only slot");
        }

        beginTest ("datePickerDirectlyInModalIsAccepted");
        {
            FmHarness h;
            h.load ("root = Modal(\"Pick\", false, [dp])\n"
                    "dp = DatePicker(\"when\")\n");
            expect (! cfHasDiag (h, "type-mismatch", "Modal", "/children/0"), "Modal.children is component-only, so a DatePicker is accepted");
            expect (h.at ("root") != nullptr, "the Modal renders");
        }

        // The run-time case: a Modal reached through a reference that depends on `$show` was always kept (matches lang-core). The test proves the modal still opens its
        // overlay and the DatePicker's popover opens above it inside a card, with no desktop window.
        beginTest ("datePickerInModalThroughRuntimeReference");
        {
            const auto windowsBefore = juce::Desktop::getInstance().getNumComponents();
            FmHarness h;
            h.load ("$show = false\n"
                    "root = Stack([opener, block])\n"
                    "opener = Button(\"Open\", Action([@Set($show, true)]))\n"
                    "block = CompositeCardBlock([k, k2])\n"
                    "k = CompositeCardItem(\"k\", Text(\"text\", \"Header\"), [dlg])\n"
                    "dlg = Modal(\"Pick a day\", $show, [f])\n"
                    "f = Form(\"pick\", Buttons([]), [fc])\n"
                    "fc = FormControl(\"When\", dp)\n"
                    "dp = DatePicker(\"when\", \"single\", {}, \"2026-03-07\")\n"
                    "k2 = CompositeCardItem(\"k2\", Text(\"text\", \"Other\"))\n");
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
                expect (overlay.content() != nullptr && overlay.isShowing (*overlay.content()), "the modal is still open under it");
                overlay.hidePopover();
            }

            expectEquals (juce::Desktop::getInstance().getNumComponents(), windowsBefore, "no desktop window was created");
        }

        // Ruling 11 (source values, through theme tokens). Reference: contextCardBlock.css, compositeCardBlock.css, visualCardBlock.css.
        beginTest ("contextTintsAndInk");
        {
            const auto prog = [] (bool clickable)
            {
                return "root = ContextCardBlock([a, b]" + cfTail (clickable)
                     + "a = ContextCardItem(\"a\", \"Alpha\", \"Body\")\n"
                       "b = ContextCardItem(\"b\", \"Beta\", \"Body\", \"gray\")\n";
            };

            FmHarness stat, live;
            stat.load (prog (false));
            live.load (prog (true));
            const auto& t = theme::themeOf (stat.panel);
            expect (cfNear (cfProbe (stat.at ("a"), 280), t.panel), "static: the subtle tint (highlight-subtle)");
            expect (cfNear (cfProbe (stat.at ("b"), 280), t.field), "static with bgColor gray: the stronger tint (--variant-gray)");
            expect (cfNear (cfProbe (live.at ("a"), 280), t.field), "clickable: the stronger tint (highlight)");

            const auto png = fmPng();
            const auto base = juce::ImageFileFormat::loadFrom (png.getData(), png.getSize()).getPixelAt (0, 0);

            for (const auto th : { theme::Theme::light, theme::Theme::dark })
            {
                FmHarness h;
                h.panel.setImageFetcher (fmCannedImages());
                h.panel.setTheme (th);
                h.load ("root = ContextCardBlock([a])\n"
                        "a = ContextCardItem(\"a\", \"Alpha\", \"Body\", null, \"https://example.test/a.png\", \"x\")\n");
                fmPump (200);
                const auto& tk = theme::themeOf (h.panel);
                const float overlay = th == theme::Theme::dark ? 0.6f : 0.5f;   // --openui-overlay: 0.4 light, raised to 0.5 (Ruling 15); 0.6 dark
                expect (cfNear (cfProbe (h.at ("a"), 280), base.overlaidWith (tk.display.withAlpha (overlay))), "the overlay is 0.5 in light (the reference 0.4, Ruling 15) and 0.6 in dark");

                if (auto* title = cfFindLabel (h.at ("a"), "Alpha"))
                {
                    const auto c = title->findColour (juce::Label::textColourId);
                    expect (cfNear (c.withAlpha (1.0f), tk.displayInk) && std::abs (c.getFloatAlpha() - 0.6f) < 0.02f, "the title over an image is white at 0.6");
                }
                else
                {
                    expect (false, "the title label exists");
                }
            }
        }

        beginTest ("compositeBodyGapTintAndFooterOrder");
        {
            const auto prog = [] (bool clickable)
            {
                return "root = CompositeCardBlock([k0, k1]" + cfTail (clickable)
                     + "k0 = CompositeCardItem(\"k0\", Text(\"text\", \"H\"), [t1, t2], {button: buy, price: price})\n"
                       "t1 = Text(\"text\", \"one\")\n"
                       "t2 = Text(\"text\", \"two\")\n"
                       "price = BoldText(\"text\", \"$9\")\n"
                       "buy = Button(\"Buy\", @ToAssistant(\"buy\"), \"primary\")\n"
                       "k1 = CompositeCardItem(\"k1\", Text(\"text\", \"H1\"))\n";
            };

            FmHarness stat, live;
            stat.load (prog (false));
            live.load (prog (true));
            auto* k0 = stat.at ("k0");
            expect (k0 != nullptr && stat.at ("t1") != nullptr && stat.at ("t2") != nullptr && stat.at ("price") != nullptr && stat.at ("buy") != nullptr);

            if (k0 != nullptr && stat.at ("t1") != nullptr && stat.at ("t2") != nullptr && stat.at ("price") != nullptr && stat.at ("buy") != nullptr)
            {
                k0->setSize (320, k0->getPreferredHeight (320) + 60);
                k0->resized();
                expectEquals (stat.at ("t2")->getY() - stat.at ("t1")->getBottom(), 12, "body children are 12 px apart (--openui-space-m)");
                expect (stat.at ("price")->getBottom() <= stat.at ("buy")->getY(), "the price is above the button whatever order the keys were written in");
            }

            const auto& t = theme::themeOf (stat.panel);
            expect (cfNear (cfProbe (stat.at ("k0"), 320), t.ground), "static: the sunk-light background");
            expect (cfNear (cfProbe (live.at ("k0"), 320), t.panel), "clickable: the foreground background");
        }

        beginTest ("visualTintAndBorder");
        {
            const auto prog = [] (bool clickable)
            {
                return "root = VisualCardBlock([v0, v1]" + cfTail (clickable)
                     + "v0 = VisualCardItem(BoldText(\"text\", \"One\"), \"v0\")\n"
                       "v1 = VisualCardItem(BoldText(\"text\", \"Two\"), \"v1\")\n";
            };

            FmHarness stat, live;
            stat.load (prog (false));
            live.load (prog (true));
            const auto& t = theme::themeOf (stat.panel);
            // The gradient (0.12 at the top to 0.56 at the bottom of the 280 px card) lies over the tint whether or not there is a picture.
            const auto washed = t.panel.overlaidWith (t.display.withAlpha (0.12f + (0.56f - 0.12f) * 140.5f / 280.0f));
            expect (cfNear (cfProbe (stat.at ("v0"), 320, 5, 140), washed), "static: highlight-subtle under the gradient, the same tone as Context");
            expect (cfNear (cfProbe (live.at ("v0"), 320, 5, 140), washed), "clickable: the same background");
            expect (cfNear (cfProbe (stat.at ("v0"), 320, 0, 140), washed.overlaidWith (t.border)), "static: the default border");
            expect (cfNear (cfProbe (live.at ("v0"), 320, 0, 140), washed.overlaidWith (theme::secondaryInkOf (live.panel))),
                    "clickable: the interactive border always, not only on hover");
        }

        // Task 3.6 review, Important 2: the keyed address of an inline object-literal footer (m5-rulings-cards.md Ruling 10) keeps its children
        // through a re-parse and removes them with the footer.
        beginTest ("inlineFooterKeepsIdentityAndGoesAway");
        {
            FmHarness h;
            h.load ("root = CompositeCardBlock([k0, k1])\n"
                    "k0 = CompositeCardItem(\"id0\", Text(\"text\", \"H\"), [], {price: BoldText(\"text\", \"$9\"), button: Button(\"Buy\", @ToAssistant(\"b\"))})\n"
                    "k1 = CompositeCardItem(\"id1\", Text(\"text\", \"H1\"))\n");
            juce::Component::SafePointer<juce::Component> price (h.at ("k0/footer/price")), button (h.at ("k0/footer/button"));
            expect (price != nullptr && button != nullptr, "the inline footer children mount at the object's address plus the key");

            const auto builds = h.panel.reconciler().builds();
            h.patch ("k0 = CompositeCardItem(\"id0\", Text(\"text\", \"H\"), [], {price: BoldText(\"text\", \"$10\"), button: Button(\"Buy now\", @ToAssistant(\"b\"))})\n");
            expect (h.at ("k0/footer/price") == price.getComponent() && h.at ("k0/footer/button") == button.getComponent(), "the same instances after the re-parse");
            expectEquals (h.panel.reconciler().builds(), builds, "nothing was rebuilt");

            h.patch ("k0 = CompositeCardItem(\"id0\", Text(\"text\", \"H\"))\n");
            expect (h.at ("k0/footer/price") == nullptr && h.at ("k0/footer/button") == nullptr, "removing the footer removes its children");
            expect (price == nullptr && button == nullptr, "and destroys them");
        }

        // Reconciler::mountValue walks a plain DynamicObject slot value (CompositeCardItem's footer) property by property. A ComponentValue is
        // also a DynamicObject and its properties ARE in the property map (ArgCheck sets them), so without the typeid guard a component that
        // visit() declined (here: "t" is already mounted as the header, a duplicate-reference) would be walked as if it were a literal and its
        // children mounted under the footer's keys. The value tree is built by hand: no program can reach this shape, because the footer's schema
        // (price: BoldText | MetricIndicatorWithStrikethrough, button: Button) rejects a Stack and drops the whole footer before the reconciler
        // sees it, so a program-based version of this test could not tell the guard from its absence.
        beginTest ("aDeclinedComponentInASlotObjectIsNotWalkedAsALiteral");
        {
            auto registry = fmRegistry();
            render::Reconciler reconciler (registry, registry.librarySpec());

            juce::var text (new lang::ComponentValue ("Text", "x"));
            text.getDynamicObject()->setProperty ("text", "inner");

            auto* shared = new lang::ComponentValue ("Stack", "t");
            shared->name = "t";
            shared->setProperty ("children", juce::Array<juce::var> { text });
            const juce::var sharedValue (shared);

            juce::DynamicObject::Ptr footer (new juce::DynamicObject());   // a plain literal, as the evaluator builds one
            footer->setProperty ("button", sharedValue);

            auto* item = new lang::ComponentValue ("CompositeCardItem", "k");
            item->name = "k";
            item->setProperty ("header", sharedValue);
            item->setProperty ("footer", juce::var (footer.get()));

            lang::Evaluated evaluated;
            evaluated.root = juce::var (item);
            evaluated.entry = "k";

            lang::Store store;
            render::RenderContext ctx;
            expect (reconciler.reconcile (evaluated, store, ctx) != nullptr, "the item mounts");   // the root is owned by the reconciler

            const auto addresses = reconciler.addresses();
            int under = 0;

            for (const auto& address : addresses)
                if (address.startsWith ("k/"))
                    ++under;

            expectEquals (under, 0, "nothing mounts under any key of the footer: " + addresses.joinIntoString (", "));
            expect (addresses.contains ("t"), "the header mounted it once");
            expectEquals (reconciler.diagnostics().size(), (size_t) 1, "one duplicate-reference for the second mention");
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
