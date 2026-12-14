#include "../FormTestHarness.h"
#include "../SnapshotCompare.h"
#include <openui_juce/components/markdown/MdView.h>
#include <openui_juce/components/ToneLabel.h>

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

    juce::String mdEscaped (const juce::String& t)  { return t.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("\n", "\\n"); }

    struct MrTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }

        void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            lang::ToolResult r;
            r.ok = false;
            r.code = "tool-error";
            done (std::move (r));
        }
    };


    /** A plain column root: gives the tests a custom root whose onPreferredSizeChanged they can spy on. */
    struct MrCountingRoot final : render::RenderedComponent
    {
        void update (const render::ComponentProps&, const render::RenderContext&) override {}

        int getPreferredHeight (int width) override
        {
            int total = 0;

            for (auto* c : getChildren())
                if (auto* r = dynamic_cast<render::RenderedComponent*> (c))
                    total += r->getPreferredHeight (width);

            return total;
        }

        void resized() override
        {
            int y = 0;

            for (auto* c : getChildren())
                if (auto* r = dynamic_cast<render::RenderedComponent*> (c))
                {
                    const auto h = r->getPreferredHeight (getWidth());
                    r->setBounds (0, y, getWidth(), h);
                    y += h;
                }
        }
    };

    /** The OpenUI view and the label that hosts it, as a screen reader reaches it. */
    juce::Label* mdHostLabel (MdTextView& v)  { return dynamic_cast<juce::Label*> (v.getParentComponent()); }

    /** Presses and releases the mouse on whatever sits at `p` (in `root`'s coordinates), the way a click reaches it. */
    juce::Component* mdClickAt (juce::Component& root, juce::Point<int> p)
    {
        auto* target = root.getComponentAt (p);

        if (target == nullptr)
            return nullptr;

        const auto local = target->getLocalPoint (&root, p.toFloat());
        const auto now = juce::Time::getCurrentTime();
        const auto make = [&] (bool up)
        {
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), local,
                                     up ? juce::ModifierKeys() : juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                     1.0f, juce::MouseInputSource::defaultOrientation, 0.0f, 0.0f, 0.0f, target, target, now, local, now, 1, false);
        };

        target->mouseDown (make (false));
        target->mouseUp (make (true));
        return target;
    }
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
            h.load ("root = Stack([hdr, card, lb, co, tc, st])\n"
                    "hdr = CardHeader(\"**t**\", \"**s**\")\n"
                    "card = Card([hdr2])\nhdr2 = CardHeader(\"**c**\")\n"
                    "lb = ListBlock([li])\nli = ListItem(\"**i**\", \"**d**\")\n"
                    "$show = true\nco = Callout(\"info\", \"**ct**\", \"d\", $show)\n"
                    "tc = TextCallout(\"info\", \"**tt**\", \"d\")\n"
                    "st = Steps([a])\na = StepsItem(\"**step**\", \"d\")\n");
            h.panel.setSize (480, 900);
            tests::renderAt (h.panel, 480);

            // A plain text is not a markdown view at all (checked on the views, not on the label text).
            for (auto* v : mdViewsIn (&h.panel))
                for (const char* marker : { "**t**", "**s**", "**c**", "**i**", "**ct**", "**tt**", "**step**" })
                    expect (! v->markdown().contains (marker), juce::String ("a plain text is not a markdown view: ") + marker);

            expectEquals ((int) mdViewsIn (h.at ("hdr")).size(), 0, "CardHeader has no markdown view");
            expectEquals ((int) mdViewsIn (h.at ("tc")).size(), 0, "TextCallout (title and description) has no markdown view");
            expectEquals ((int) mdViewsIn (h.at ("li")).size(), 0, "ListItem has no markdown view");

            // The Callout and the step each have exactly one view, for the description and the details, never the title.
            expectEquals ((int) mdViewsIn (h.at ("co")).size(), 1, "Callout: the description only");
            expectEquals ((int) mdViewsIn (h.at ("st")).size(), 1, "StepsItem: the details only");
            // ContextCard is Track 3 (MOO-951) and is not in this worktree; its title is covered when it lands.
        }

        beginTest ("commonMarkProfileInCalloutAndSteps: a table, ~~x~~, a task list and a single newline stay literal (reference Callout/index.tsx:6,46; Steps/index.tsx:6,33)");
        {
            const juce::String text = "| a | b |\n|---|---|\n| 1 | 2 |\n\n~~x~~\n\n- [ ] task\n\nline1\nline2";
            const auto escaped = mdEscaped (text);
            FmHarness h;
            h.load ("$show = true\nroot = Stack([co, st, tc])\n"
                    "co = Callout(\"info\", \"T\", \"" + escaped + "\", $show)\n"
                    "st = Steps([a])\na = StepsItem(\"First\", \"" + escaped + "\")\n"
                    "tc = TextContent(\"" + escaped + "\")\n");
            h.panel.setSize (480, 1600);
            tests::renderAt (h.panel, 480);

            const auto viewOf = [&] (const char* address) -> MdTextView*
            {
                auto views = mdViewsIn (h.at (address));
                return views.empty() ? nullptr : views.front();
            };

            auto* full = viewOf ("tc");
            expect (full != nullptr);

            for (auto* address : { "co", "st" })
            {
                auto* v = viewOf (address);
                expect (v != nullptr, juce::String (address) + ": a markdown view holds the text");

                if (v == nullptr || full == nullptr)
                    continue;

                const auto plain = v->plainText();
                expect (plain.contains ("~~x~~"), juce::String (address) + ": ~~x~~ is literal");
                expect (plain.contains ("[ ]"), juce::String (address) + ": the task list marker is literal");
                expect (plain.contains ("|"), juce::String (address) + ": the table pipes are literal");
                expect (! full->plainText().contains ("~~x~~"), "control: TextContent (GFM) strikes it through");
                expect (v->heightFor (400) != full->heightFor (400), juce::String (address) + ": laid out differently from the GFM profile");
            }
        }

        beginTest ("singleNewlineIsSoftInCommonMark: Callout and Steps join line1/line2 on one line, TextContent (breaks) makes two");
        {
            FmHarness h;
            h.load ("$show = true\nroot = Stack([co, co1, st, st1, tc, tc1])\n"
                    "co = Callout(\"info\", \"T\", \"line1\\nline2\", $show)\nco1 = Callout(\"info\", \"T\", \"line1 line2\", $show)\n"
                    "st = Steps([a])\na = StepsItem(\"First\", \"line1\\nline2\")\n"
                    "st1 = Steps([a1])\na1 = StepsItem(\"First\", \"line1 line2\")\n"
                    "tc = TextContent(\"line1\\nline2\")\ntc1 = TextContent(\"line1 line2\")\n");
            h.panel.setSize (480, 1600);
            tests::renderAt (h.panel, 480);
            const auto heightOf = [&] (const char* address)
            {
                auto views = mdViewsIn (h.at (address));
                return views.empty() ? -1 : views.front()->heightFor (400);   // wide enough for both words on one line
            };

            expect (heightOf ("co") > 0 && heightOf ("tc") > 0);
            expectEquals (heightOf ("co"), heightOf ("co1"), "Callout: a single newline is a space (one line)");
            expectEquals (heightOf ("st"), heightOf ("st1"), "StepsItem: a single newline is a space (one line)");
            expect (heightOf ("tc") > heightOf ("tc1"), "control: TextContent (remark-breaks) makes the newline a line break");
            expect (heightOf ("co") < heightOf ("tc"), "Callout is shorter than the same text in TextContent");
        }

        beginTest ("streamedReplyStaysMarkdown: every prefix, each ending in a newline too, keeps one view in Markdown mode");
        {
            FmHarness h;
            h.load ("root = Stack([t])\nt = TextContent(\"x\")\n");
            h.panel.setSize (400, 600);
            const juce::String reply = "Intro\n\n- a\n- b\n\nEnd\n";
            MdTextView* first = nullptr;

            for (int n = 1; n <= reply.length(); ++n)
            {
                const auto prefix = reply.substring (0, n);
                h.patch ("t = TextContent(\"" + mdEscaped (prefix) + "\")\n");
                tests::renderAt (h.panel, 400);
                auto views = mdViewsIn (h.at ("t"));
                expectEquals ((int) views.size(), 1, "one view for prefix " + juce::String (n));

                if (views.size() != 1)
                    continue;

                if (first == nullptr)
                    first = views.front();

                expect (views.front() == first, "the same view instance for prefix " + juce::String (n));
                expectEquals (views.front()->markdown(), prefix, "the view holds the prefix as typed");
                expect (views.front()->isVisible(), "the view stays visible");
                expect (! prefix.containsNonWhitespaceChars() || ! views.front()->textFonts().empty(),
                        "the view draws the prefix (a glyph run exists) at " + juce::String (n));
            }
        }

        beginTest ("markdownTextIsReadAsPlainTextByAScreenReader: the accessibility handler reports the plain text, not the source");
        {
            FmHarness h;
            h.load ("root = Stack([t, c])\nt = Text(\"text\", \"**b** `c` [l](https://x.test/a)\")\n"
                    "c = TextContent(\"# Head\\n\\n- one\\n- two\")\n");
            h.panel.setSize (400, 400);
            tests::renderAt (h.panel, 400);

            for (auto* address : { "t", "c" })
            {
                auto views = mdViewsIn (h.at (address));
                expect (! views.empty(), juce::String (address) + ": has a view");

                if (views.empty())
                    continue;

                auto* label = mdHostLabel (*views.front());
                expect (label != nullptr);

                if (label == nullptr)
                    continue;

                // Offscreen there is no native window, so Component::getAccessibilityHandler() answers null (juce_Component.cpp:3372,
                // getWindowHandle). The handler the label would hand a screen reader is built directly instead.
                auto* tone = dynamic_cast<render::ToneLabel*> (label);
                expect (tone != nullptr, juce::String (address) + ": the host label is a ToneLabel");

                if (tone == nullptr)
                    continue;

                const auto owned = tone->createAccessibilityHandler();
                auto* handler = owned.get();
                expect (handler != nullptr, juce::String (address) + ": the label builds a handler");

                if (handler == nullptr)
                    continue;

                const auto plain = views.front()->plainText();
                expect (plain.isNotEmpty());
                expectEquals (handler->getTitle(), plain, juce::String (address) + ": the title is the plain text");
                expect (! handler->getTitle().containsAnyOf ("*`#"), juce::String (address) + ": no markup in the title");
                auto* value = handler->getValueInterface();
                expect (value != nullptr);

                if (value != nullptr)
                    expectEquals (value->getCurrentValueAsString(), plain, juce::String (address) + ": the value is the plain text");

                expectEquals (label->getTitle(), juce::String(), "no title is set on the component: the reconciler owns it (R11 rule 3)");
            }
        }

        beginTest ("sizeNeutralUpdateDoesNotRelayoutTheRoot: update() runs with text and style unchanged and asks for no re-measure");
        {
            // The reconciler skips update() for identical props (Reconciler.cpp:377), so an identical re-parse proves nothing. These cases
            // change a prop that does not affect size (a callout variant, an icon, an icon variant; an ImageText src is not one, a new
            // image legitimately asks to be measured again), so update() runs and reaches
            // TextBlock::changed() with every run clean: the guard decides. `updates()` proves update() really ran.
            struct Case { juce::String name, body, neutral, extra, grown, grownExtra; };
            const juce::String w = "word word word word word word word word word word word word word word word word word word word word word word ";
            const std::vector<Case> cases {
                { "Callout variant", "Callout(\"info\", \"T\", \"**d**\", $show)", "Callout(\"warning\", \"T\", \"**d**\", $show)", "$show = true\n",
                  "Callout(\"info\", \"T\", \"**d** " + w + "\", $show)", "$show = true\n" },
                { "IconText icon", "IconText(Icon(\"star\"), \"neutral\", \"m\", \"**t**\", \"sub\")", "IconText(Icon(\"plus\"), \"neutral\", \"m\", \"**t**\", \"sub\")", "",
                  "IconText(Icon(\"star\"), \"neutral\", \"m\", \"**t** " + w + "\", \"sub\")", "" },
                { "IconText variant", "IconText(Icon(\"star\"), \"neutral\", \"m\", \"**t**\", \"sub\")", "IconText(Icon(\"star\"), \"info\", \"m\", \"**t**\", \"sub\")", "",
                  "IconText(Icon(\"star\"), \"neutral\", \"m\", \"**t** " + w + "\", \"sub\")", "" },
            };

            for (auto& c : cases)
            {
                render::ComponentRegistry registry;
                render::registerStandardComponents (registry);
                registry.add ({ "Counter",
                                juce::JSON::parse (R"({"type":"object","properties":{"children":{"type":"array","items":{}}},"required":["children"]})"),
                                "A counting column", { "children" }, [] { return std::make_unique<MrCountingRoot>(); } });
                MrTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (300, 800);
                panel.push (c.extra + "root = Counter([" + c.body + "])\n");
                panel.end();
                panel.flushForTesting();

                // Inside a pass the Panel's handler does nothing (Panel.cpp:300), so root re-layouts cannot see the guard. The handler
                // is only replaced at the END of a pass (Panel.cpp:298), so one installed here is the one invalidatePreferredSize()
                // reaches during update(): it counts every "my size changed" request a control makes.
                int asked = 0;
                const auto spy = [&]
                {
                    auto* root = dynamic_cast<render::RenderedComponent*> (panel.reconciler().find ("root"));
                    expect (root != nullptr, c.name + ": root found");

                    if (root != nullptr)
                        root->onPreferredSizeChanged = [&asked] { ++asked; };
                };

                const auto updates = panel.reconciler().updates();
                spy();
                panel.applyPatch (c.extra + "root = Counter([" + c.neutral + "])\n");
                panel.flushForTesting();
                expect (panel.reconciler().updates() > updates, c.name + ": update() ran");
                expectEquals (asked, 0, c.name + ": a size-neutral update asks for no re-measure");

                // Control: the spy does see a real change (the text wraps onto more lines).
                asked = 0;
                spy();
                panel.applyPatch (c.grownExtra + "root = Counter([" + c.grown + "])\n");
                panel.flushForTesting();
                expect (asked > 0, c.name + ": a text that wraps asks for a re-measure");
            }
        }

        beginTest ("calloutVisibilityChangeAsksForAReMeasure: a hidden callout has height 0, so showing it with the same text must invalidate");
        {
            // M-1: `shown` was not in the guard's key, so a toggle with identical text asked nobody to measure again.
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            MrTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 800);
            const auto program = [] (const char* shown)
            {
                return juce::String ("$show = ") + shown + "\nroot = Stack([c])\nc = Callout(\"info\", \"T\", \"**d**\", $show)\n";
            };
            panel.push (program ("true"));
            panel.end();
            panel.flushForTesting();

            int asked = 0;
            const auto spy = [&]
            {
                auto* root = dynamic_cast<render::RenderedComponent*> (panel.reconciler().find ("root"));
                expect (root != nullptr);

                if (root != nullptr)
                    root->onPreferredSizeChanged = [&asked] { ++asked; };
            };

            for (const char* next : { "false", "true" })
            {
                asked = 0;
                spy();
                panel.applyPatch (program (next));
                panel.flushForTesting();
                expect (asked > 0, juce::String ("show = ") + next + ": the callout asked for a re-measure");
            }
        }

        // Moved here from LayoutTextTests (Track 2 review M-8). Ruling M7: TextContent is Markdown whatever its newlines, as in the
        // reference (TextContentWrapper.tsx:56-74: remark-gfm + remark-breaks). "a\n\nb" is two paragraphs, a leading or trailing blank
        // line is not content, and a single newline is a hard break.
        beginTest ("blankLinesAreMeasuredAndDrawn: Markdown heights, exactly the Markdown line count, no truncation");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            MrTools tools;
            const auto heightOf = [&] (const juce::String& text, MdTextView** viewOut = nullptr, int* viewHeight = nullptr)
            {
                render::Panel panel (registry, {}, tools);
                panel.setSize (300, 600);
                panel.push ("root = TextContent(\"" + text.replace ("\r", "\\r").replace ("\n", "\\n") + "\")\n");
                panel.end();
                panel.flushForTesting();
                auto* root = panel.reconciler().find ("root");
                MdTextView* shownView = nullptr;

                for (auto* v : mdViewsIn (root))
                    if (v->markdown().isNotEmpty())
                        shownView = v;

                expect (shownView != nullptr, "the text is drawn by a Markdown view");

                if (viewOut != nullptr && shownView != nullptr)
                {
                    *viewOut = shownView;
                    const auto glyphs = [] (const juce::String& str)
                    {
                        int n = 0;

                        for (auto ch : str)
                            if (! juce::CharacterFunctions::isWhitespace (ch))
                                ++n;

                        return n;
                    };

                    expectEquals (glyphs (shownView->plainText()), glyphs (text), "every glyph is drawn");
                    expect (root != nullptr && root->getHeight() >= shownView->heightFor (shownView->getWidth()),
                            "the root covers the view's own height");

                    if (viewHeight != nullptr)
                        *viewHeight = shownView->heightFor (shownView->getWidth());
                }

                return root != nullptr ? root->getHeight() : -1;
            };

            const auto one = heightOf ("a");
            const auto box = heightOf ("a\r\nb") - one;
            expect (one > 0 && box > 0, "a hard break adds one line box");

            // Exactly the Markdown line count: a paragraph break adds a line box and the paragraph gap.
            for (const char* text : { "a\n\nb", "a\n\n\nb", "a\r\n\r\nb" })
            {
                MdTextView* view = nullptr;
                expectEquals (heightOf (text, &view), one + box + (int) openui::render::markdown::mdParagraphGap,
                              "two paragraphs: " + juce::String (text).replace ("\r", "\\r").replace ("\n", "\\n"));
            }

            expectEquals (heightOf ("a\r\nb"), one + box, "a hard break is two lines");

            for (const char* text : { "\na", "a\n", "a\n\n" })
            {
                MdTextView* view = nullptr;
                expectEquals (heightOf (text, &view), one, "one line: " + juce::String (text).replace ("\n", "\\n"));
            }
        }

        beginTest ("hostLookColoursCode: under a light and a dark host look a fenced block's text is the host ink and reads on its ground");
        {
            // M-10: the code ground (`display`), its text (`codePlain`) and the task box (`primary`/`onPrimary`) came from the light tokens
            // under any host look. A fenced block alone has one run, so its colour is read off textColours().
            for (const bool dark : { false, true })
            {
                juce::LookAndFeel_V4 host (dark ? juce::LookAndFeel_V4::getDarkColourScheme() : juce::LookAndFeel_V4::getLightColourScheme());
                FmHarness h;
                h.load ("root = TextContent(\"```\\nx = 1\\n```\")\n");
                h.panel.setLookAndFeel (&host);
                h.panel.flushForTesting();
                tests::renderAt (h.panel, 420);
                const auto ink = host.findColour (juce::Label::textColourId);
                const auto ground = host.findColour (juce::ResizableWindow::backgroundColourId);
                const juce::String which = dark ? "dark host: " : "light host: ";
                MdTextView* shown = nullptr;

                for (auto* v : mdViewsIn (h.at ("root")))
                    if (v->markdown().isNotEmpty())
                        shown = v;

                expect (shown != nullptr, which + "the block is drawn by a Markdown view");

                if (shown != nullptr)
                {
                    const auto runs = shown->textColours();
                    expect (! runs.empty(), which + "has a text run");

                    for (auto run : runs)
                    {
                        expect (run == ink, which + "the code text is the host's ink");
                        expectGreaterOrEqual (fmContrast (run, ground), 4.5, which + "and reads on the host ground");
                    }
                }

                h.panel.setLookAndFeel (nullptr);
            }
        }

        beginTest ("streamingCostOfOneLongParagraph: 1,500 characters one at a time, worst chunk and total (Track 2 review M-9, Ruling M12)");
        {
            // Measured, not asserted against the clock: a wall-clock bound would flake under load. The numbers go to the log; the only
            // check is that the stream ends on a laid out paragraph. The 20,000 character figures are in Ruling M12 (a run that long
            // takes minutes, too slow for the suite).
            juce::String paragraph;

            while (paragraph.length() < 1500)
                paragraph << "word" << juce::String (paragraph.length() % 97) << " ";

            paragraph = paragraph.substring (0, 1500);

            for (const char* component : { "MarkDownRenderer", "TextContent" })
            {
                render::ComponentRegistry registry;
                render::registerStandardComponents (registry);
                MrTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (420, 800);
                panel.push (juce::String ("root = ") + component + "(\"");

                double worstMs = 0.0, totalMs = 0.0;
                int worstAt = 0;

                for (int i = 0; i < paragraph.length(); ++i)
                {
                    const auto start = juce::Time::getHighResolutionTicks();
                    panel.push (paragraph.substring (i, i + 1));
                    panel.flushForTesting();
                    const auto ms = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) * 1000.0;
                    totalMs += ms;

                    if (ms > worstMs)
                    {
                        worstMs = ms;
                        worstAt = i;
                    }

                    if ((i + 1) % 500 == 0)
                        logMessage (juce::String (component) + ": " + juce::String (i + 1) + " chars, worst so far " + juce::String (worstMs, 2)
                                    + " ms, total " + juce::String (totalMs / 1000.0, 2) + " s");
                }

                panel.push ("\")\n");
                panel.end();
                panel.flushForTesting();
                double load[3] = { 0, 0, 0 };
                getloadavg (load, 3);
                logMessage (juce::String (component) + ": 1500 chars one at a time: worst chunk " + juce::String (worstMs, 2)
                            + " ms (at char " + juce::String (worstAt) + "), total " + juce::String (totalMs / 1000.0, 2)
                            + " s, mean " + juce::String (totalMs / 1500.0, 3) + " ms, load average " + juce::String (load[0], 2));
                auto* root = panel.reconciler().find ("root");
                expect (root != nullptr && root->getHeight() > 0, juce::String (component) + ": the stream ends on a laid out paragraph");
            }
        }

        beginTest ("themeSwitchReachesMarkdownColours: one Text switches light to dark and its ink and link colours follow");
        {
            FmHarness h;
            h.load ("root = Stack([t])\nt = Text(\"text\", \"plain [l](https://x.test/a)\")\n");
            h.panel.setSize (300, 100);
            tests::renderAt (h.panel, 300);
            const auto& light = theme::tokensFor (theme::Theme::light);
            const auto& dark = theme::tokensFor (theme::Theme::dark);
            // A Text holds two runs, each its own view (the second is empty); the one that carries the text is the subject.
            const auto findView = [&]() -> MdTextView*
            {
                for (auto* v : mdViewsIn (h.at ("t")))
                    if (v->markdown().contains ("plain"))
                        return v;

                return nullptr;
            };

            auto* view = findView();
            expect (view != nullptr);

            if (view == nullptr)
                return;

            const auto before = view->textColours();
            const auto contains = [] (const std::vector<juce::Colour>& all, juce::Colour c)
            {
                return std::find (all.begin(), all.end(), c) != all.end();
            };
            expect (contains (before, light.link), "light: the link wears the light link token");
            expect (! contains (before, dark.link), "light: not the dark one");

            h.panel.setTheme (theme::Theme::dark);
            tests::renderAt (h.panel, 300);
            expect (findView() == view, "the same view instance survives the switch");
            const auto now = view->textColours();
            expect (contains (now, dark.link), "dark: the link wears the dark link token");
            expect (! contains (now, light.link), "dark: no light link left");
            expect (! before.empty() && ! now.empty() && now.front() != before.front(), "the ink changed with the theme");

            h.panel.setTheme (theme::Theme::light);
            tests::renderAt (h.panel, 300);
            expect (contains (view->textColours(), light.link), "and back to light");
        }

        beginTest ("optionCardsLinkClick: a click on a link opens it and does not toggle; a click off it toggles (offscreen, no window)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [t])\n"
                    "t = OptionCards(\"g\", \"multiple\", [OptionCard(\"a\", \"" + mdBody() + "\", \"sub\")])\n");
            h.panel.setSize (480, 400);
            h.panel.setVisible (true);   // getComponentAt skips an invisible component; there is still no window or peer
            tests::renderAt (h.panel, 480);
            MdTextView* view = nullptr;

            for (auto* v : mdViewsIn (h.at ("t")))
                if (v->markdown() == mdBody())
                    view = v;

            expect (view != nullptr);

            if (view == nullptr)
                return;

            auto* pill = dynamic_cast<juce::Button*> (view->getParentComponent());
            expect (pill != nullptr, "the title view sits in the card button");

            if (pill == nullptr)
                return;

            expect (! pill->getToggleState());
            h.events.clear();
            const auto link = view->linkBounds (0).getCentre().toInt();
            const auto* hitLink = mdClickAt (h.panel, h.panel.getLocalPoint (view, link));
            expect (hitLink == view, juce::String ("the link press lands on the markdown view, not ") + (hitLink != nullptr ? typeid (*hitLink).name() : "nothing"));
            expect (! h.events.empty() && h.events[0].type == "open_url", "the link click dispatches open_url");
            expect (! pill->getToggleState(), "a click on the link does not toggle the card");

            h.events.clear();
            const auto* hitCard = mdClickAt (h.panel, h.panel.getLocalPoint (pill, juce::Point<int> (3, 3)));
            expect (hitCard == pill, juce::String ("the off-link press lands on the card, not ") + (hitCard != nullptr ? typeid (*hitCard).name() : "nothing"));
            expect (pill->getToggleState(), "a click off the link toggles the card");
            expect (h.events.empty() || h.events[0].type != "open_url", "and opens nothing");
        }
    }
};

static MarkdownRetrofitTests markdownRetrofitTests;
