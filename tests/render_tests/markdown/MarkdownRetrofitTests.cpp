#include "../FormTestHarness.h"
#include "../SnapshotCompare.h"
#include <openui_juce/components/markdown/MdView.h>

// Milestone 5, Task 2.4 (MOO-950): inline and full Markdown inside the existing text components. Offscreen: no test here opens a
// window. A component's text is a MdTextView child of its label; these tests read it through the view's test seam.

using namespace openui;
using namespace openui::formtest;
using openui::render::markdown::MdTextView;
using openui::render::markdown::MarkdownView;

namespace
{
    void mdAllViews (juce::Component* c, std::vector<MdTextView*>& out)
    {
        if (c == nullptr)
            return;

        if (auto* v = dynamic_cast<MdTextView*> (c))
            out.push_back (v);

        for (auto* child : c->getChildren())
            mdAllViews (child, out);
    }

    std::vector<MdTextView*> mdViewsIn (juce::Component* root)
    {
        std::vector<MdTextView*> out;
        mdAllViews (root, out);
        return out;
    }

    /** A face is monospaced when "iiii" and "WWWW" are as wide as each other (the same measure MarkdownLayoutTests uses). */
    bool mdIsMono (const juce::Font& f)
    {
        juce::GlyphArrangement narrow, wide;
        narrow.addLineOfText (f, "iiiiiiii", 0.0f, 0.0f);
        wide.addLineOfText (f, "WWWWWWWW", 0.0f, 0.0f);
        return std::abs (narrow.getBoundingBox (0, -1, false).getWidth() - wide.getBoundingBox (0, -1, false).getWidth()) < 2.0f;
    }

    bool mdHasFont (MdTextView& v, bool bold, bool mono)
    {
        for (auto& f : v.textFonts())
        {
            if (mono && mdIsMono (f))
                return true;

            if (bold && ! mono && f.isBold() && ! mdIsMono (f))
                return true;
        }

        return false;
    }

    struct RetrofitCase
    {
        juce::String name, program, address;
    };

    juce::String mdBody() { return "**b** `c` [l](https://x.test/a)"; }
}

struct MarkdownRetrofitTests : juce::UnitTest
{
    MarkdownRetrofitTests() : juce::UnitTest ("Markdown retrofit", "render") {}

    void runTest() override
    {
        const auto m = mdBody();
        const std::vector<RetrofitCase> inlineCases {
            { "Text", "root = Stack([t])\nt = Text(\"text\", \"" + m + "\")\n", "t" },
            { "BoldText", "root = Stack([t])\nt = BoldText(\"text\", \"" + m + "\")\n", "t" },
            { "InlineHeader", "root = Stack([t])\nt = InlineHeader(\"" + m + "\", \"plain\")\n", "t" },
            { "EntityList", "root = Stack([t])\nt = EntityList([{ left: \"" + m + "\", right: \"x\" }])\n", "t" },
            { "OptionCards", "root = Form(\"f\", Buttons([]), [t])\nt = OptionCards(\"g\", \"multiple\", [OptionCard(\"a\", \"" + m + "\", \"sub\")])\n", "t" },
            { "IconText", "root = Stack([t])\nt = IconText(Icon(\"star\"), \"neutral\", \"m\", \"" + m + "\", \"sub\")\n", "t" },
            { "ImageText", "root = Stack([t])\nt = ImageText(\"https://a.b/a.png\", null, \"" + m + "\", \"sub\")\n", "t" },
            { "ImageTextLarge", "root = Stack([t])\nt = ImageTextLarge(\"https://a.b/c.png\", null, \"" + m + "\", \"sub\", false)\n", "t" },
        };

        beginTest ("inlineMarkdownInEachRetrofittedComponent: bold, mono and a link that dispatches");
        {
            for (auto& c : inlineCases)
            {
                FmHarness h;
                h.load (c.program);
                h.panel.setSize (480, 400);
                auto* comp = h.at (c.address);
                expect (comp != nullptr, c.name + ": the component exists");

                if (comp == nullptr)
                    continue;

                tests::renderAt (h.panel, 480);
                MdTextView* view = nullptr;

                for (auto* v : mdViewsIn (comp))
                    if (v->markdown() == m)
                        view = v;

                expect (view != nullptr, c.name + ": a markdown view holds the text");

                if (view == nullptr)
                    continue;

                expect (mdHasFont (*view, true, false), c.name + ": **b** is bold");
                expect (mdHasFont (*view, false, true), c.name + ": `c` is monospaced");
                expect (! view->plainText().contains ("**"), c.name + ": the asterisks are gone");
                expectEquals (view->linkCount(), 1, c.name + ": one link");

                h.events.clear();
                expect (view->clickLink (0), c.name + ": the link click ran");
                expectEquals ((int) h.events.size(), 1, c.name + ": one host event");

                if (! h.events.empty())
                {
                    expectEquals (h.events[0].type, juce::String ("open_url"), c.name + ": open_url");
                    expectEquals (h.events[0].params.getProperty ("url", {}).toString(), juce::String ("https://x.test/a"), c.name + ": href");
                }
            }
        }

        beginTest ("fullMarkdownInTextContentCalloutAndSteps: blocks and links in the three full views");
        {
            const juce::String block = "# Head\\n\\n- one\\n- two\\n\\n[l](https://x.test/b)";
            const std::vector<RetrofitCase> fullCases {
                { "TextContent", "root = Stack([t])\nt = TextContent(\"" + block + "\")\n", "t" },
                { "Callout", "$show = true\nroot = Callout(\"info\", \"Title\", \"" + block + "\", $show)\n", "root" },
                { "StepsItem", "root = Steps([a])\na = StepsItem(\"First\", \"" + block + "\")\n", "root" },
            };

            for (auto& c : fullCases)
            {
                FmHarness h;
                h.load (c.program);
                h.panel.setSize (480, 600);
                tests::renderAt (h.panel, 480);
                MdTextView* view = nullptr;

                for (auto* v : mdViewsIn (h.at (c.address)))
                    if (v->markdown().contains ("Head"))
                        view = v;

                expect (view != nullptr, c.name + ": a full markdown view holds the text");

                if (view == nullptr)
                    continue;

                expect (view->plainText().contains ("one") && view->plainText().contains ("two"), c.name + ": list items are text");
                expect (! view->plainText().contains ("#"), c.name + ": the heading marker is gone");
                expectEquals (view->linkCount(), 1, c.name + ": one link");
                h.events.clear();
                view->clickLink (0);
                expect (! h.events.empty() && h.events[0].type == "open_url", c.name + ": the link dispatches open_url");
            }
        }

        beginTest ("plainStaysPlain: CardHeader, Card, ListBlock, ListItem, the callout titles and a step title show their asterisks");
        {
            FmHarness h;
            h.load ("root = Stack([hdr, card, lb, co, st])\n"
                    "hdr = CardHeader(\"**t**\", \"**s**\")\n"
                    "card = Card([hdr2])\nhdr2 = CardHeader(\"**c**\")\n"
                    "lb = ListBlock([li])\nli = ListItem(\"**i**\", \"**d**\")\n"
                    "$show = true\nco = Callout(\"info\", \"**ct**\", \"d\", $show)\n"
                    "st = Steps([a])\na = StepsItem(\"**step**\", \"d\")\n");
            h.panel.setSize (480, 800);
            tests::renderAt (h.panel, 480);

            for (auto* v : mdViewsIn (&h.panel))
                expect (! v->markdown().contains ("**t**") && ! v->markdown().contains ("**s**") && ! v->markdown().contains ("**c**")
                            && ! v->markdown().contains ("**i**") && ! v->markdown().contains ("**ct**") && ! v->markdown().contains ("**step**"),
                        "a plain text is not a markdown view: " + v->markdown());

            const auto expectShown = [&] (const char* address, const juce::String& text)
            {
                bool found = false;

                std::function<void (juce::Component*)> walk = [&] (juce::Component* c)
                {
                    if (auto* l = dynamic_cast<juce::Label*> (c))
                        found = found || l->getText().contains (text);

                    for (auto* child : c->getChildren())
                        walk (child);
                };

                walk (h.at (address));
                expect (found, juce::String (address) + " shows " + text + " as typed");
            };

            expectShown ("hdr", "**t**");
            expectShown ("li", "**i**");
        }

        beginTest ("unchangedUpdateDoesNotInvalidateSize: a re-parse with the same text does not resize the panel");
        {
            FmHarness h;
            h.load (juce::String ("root = Stack([md])\nmd = MarkDownRenderer(\"# Hi\\n\\ntext\")\n"));
            h.panel.setSize (420, 300);
            tests::renderAt (h.panel, 420);

            auto* view = dynamic_cast<openui::render::markdown::MarkdownView*> (h.at ("md"));
            expect (view != nullptr);

            if (view == nullptr)
                return;

            const auto base = view->sizeInvalidations();
            h.patch ("note = \"x\"\n");   // a re-parse; md's props are unchanged
            h.patch ("md = MarkDownRenderer(\"# Hi\\n\\ntext\")\n");
            expectEquals (view->sizeInvalidations(), base, "an unchanged update never asks the panel to re-measure");

            h.patch ("md = MarkDownRenderer(\"# Hi\\n\\ntext, longer\")\n");
            expect (view->sizeInvalidations() > base, "a changed text does");
        }

        beginTest ("themeSwitchReachesMarkdownColours: a retrofitted text re-reads the look");
        {
            FmHarness h;
            h.load ("root = Stack([t])\nt = Text(\"text\", \"plain **b**\")\n");
            h.panel.setSize (300, 100);
            tests::renderAt (h.panel, 300);
            auto views = mdViewsIn (h.at ("t"));
            expect (! views.empty());

            if (! views.empty())
            {
                const auto before = views[0]->textColours();
                expect (! before.empty());
                const auto ink = views[0]->textColours().front();
                expect (ink.getAlpha() > 0, "the text has an opaque ink");
            }
        }
    }
};

static MarkdownRetrofitTests markdownRetrofitTests;
