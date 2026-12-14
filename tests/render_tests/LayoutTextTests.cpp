#include <openui_juce/openui_juce.h>
#include <cmath>
#include <openui_juce/components/markdown/MdView.h>
#include <utility>

using namespace openui;

namespace
{
    struct LtTools final : lang::ToolProvider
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

    render::ComponentRegistry ltRegistry()
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);
        return r;
    }

    /** A Panel over the standard components, `width` wide, holding `program` (finished). */
    struct LtHarness
    {
        explicit LtHarness (const juce::String& program, int width = 400)
            : registry (ltRegistry()), panel (registry, {}, tools)
        {
            panel.setSize (width, 600);
            panel.push (program);
            panel.end();
            panel.flushForTesting();
        }

        render::RenderedComponent* at (const char* address)  { return panel.reconciler().find (address); }

        render::ComponentRegistry registry;
        LtTools tools;
        render::Panel panel;
    };

    int ltRootLayouts = 0;

    /** A column root that counts how often it is laid out (resized). */
    struct LtCountingRoot final : render::RenderedComponent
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
            ++ltRootLayouts;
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

    void ltCollectLabels (juce::Component& c, juce::Array<juce::Label*>& out)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* label = dynamic_cast<juce::Label*> (child))
                if (label->isVisible())
                    out.add (label);

            ltCollectLabels (*child, out);
        }
    }

    juce::Array<juce::Label*> ltLabels (juce::Component& c)
    {
        juce::Array<juce::Label*> labels;
        ltCollectLabels (c, labels);
        return labels;
    }

    juce::String ltTexts (juce::Component& c)
    {
        juce::StringArray texts;

        for (auto* l : ltLabels (c))
            texts.add (l->getText());

        return texts.joinIntoString ("|");
    }

    int ltLeafWidths = 0;

    /** A 40 x 20 leaf that counts how often its width is measured (final review I2). */
    struct LtLeaf final : render::RenderedComponent
    {
        void update (const render::ComponentProps&, const render::RenderContext&) override {}
        int getPreferredWidth (int maxWidth) override  { ++ltLeafWidths; return std::min (40, maxWidth); }
        int getPreferredHeight (int) override          { return 20; }
    };

    /** `depth` row Stacks, each the only child of the one above, with an LtLeaf at the bottom. */
    juce::String ltNestedRows (int depth)
    {
        juce::String program;

        for (int i = 0; i < depth; ++i)
            program << (i == 0 ? juce::String ("root") : "s" + juce::String (i)) << " = Stack(["
                    << (i == depth - 1 ? juce::String ("leaf") : "s" + juce::String (i + 1)) << "], \"row\")\n";

        return program + "leaf = Leaf(\"x\")\n";
    }

    juce::var ltEmbeddedLibrary()
    {
        return juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));
    }
}

struct LayoutTextTests : juce::UnitTest
{
    LayoutTextTests() : juce::UnitTest ("Layout and text", "render") {}

    void runTest() override
    {
        beginTest ("every layout and text component is registered exactly as the vendored library has it");
        {
            const auto registry = ltRegistry();
            const auto spec = registry.librarySpec();
            const auto vendored = ltEmbeddedLibrary();

            for (const char* name : { "Stack", "Separator", "TextContent", "Label", "InlineHeader", "CardHeader" })
            {
                expect (registry.find (name, spec) != nullptr, juce::String (name) + " is found in its own library spec");
                expectEquals (spec["components"][name]["signature"].toString(), vendored["components"][name]["signature"].toString());
                expectEquals (spec["components"][name]["description"].toString(), vendored["components"][name]["description"].toString());
            }
        }

        beginTest ("a row Stack with gap m lays two children side by side with the recorded gap (12)");
        {
            LtHarness h ("root = Stack([TextContent(\"AAAA\"), TextContent(\"BBBB\")], \"row\", \"m\")\n");
            auto* a = h.at ("root/children/0");
            auto* b = h.at ("root/children/1");
            expect (a != nullptr && b != nullptr, "both built");

            if (a != nullptr && b != nullptr)
            {
                expectEquals (a->getX(), 0);
                expectEquals (b->getX() - a->getRight(), 12);
                expectEquals (a->getY(), b->getY());
                expect (a->getWidth() > 0 && b->getWidth() > 0, "each is as wide as its text");
                expect (b->getRight() < 100, "and no wider: " + juce::String (b->getRight()));
            }
        }

        beginTest ("every gap token is its pixel value");
        {
            const std::pair<const char*, int> tokens[] = { { "none", 0 }, { "xs", 6 }, { "s", 8 }, { "m", 12 }, { "l", 18 },
                                                           { "xl", 24 }, { "2xl", 36 } };

            for (const auto& [token, px] : tokens)
            {
                LtHarness h ("root = Stack([TextContent(\"A\"), TextContent(\"B\")], \"row\", \"" + juce::String (token) + "\")\n");
                auto* a = h.at ("root/children/0");
                auto* b = h.at ("root/children/1");
                expect (a != nullptr && b != nullptr);

                if (a != nullptr && b != nullptr)
                    expectEquals (b->getX() - a->getRight(), px, juce::String ("row gap ") + token);

                LtHarness c ("root = Stack([TextContent(\"A\"), TextContent(\"B\")], \"column\", \"" + juce::String (token) + "\")\n");
                a = c.at ("root/children/0");
                b = c.at ("root/children/1");

                if (a != nullptr && b != nullptr)
                    expectEquals (b->getY() - a->getBottom(), px, juce::String ("column gap ") + token);
            }

            LtHarness d ("root = Stack([TextContent(\"A\"), TextContent(\"B\")])\n");   // the reference default: column, m
            auto* a = d.at ("root/children/0");
            auto* b = d.at ("root/children/1");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
                expectEquals (b->getY() - a->getBottom(), 12, "default is a column with gap m");
        }

        beginTest ("wrap: true wraps when narrower than the children, and without it they stay on one line");
        {
            const juce::String kids = "TextContent(\"aaaaaaaaaa\"), TextContent(\"bbbbbbbbbb\"), TextContent(\"cccccccccc\")";
            LtHarness wide ("root = Stack([" + kids + "], \"row\", \"m\", \"start\", \"start\", true)\n", 600);
            auto* a = wide.at ("root/children/0");
            auto* c = wide.at ("root/children/2");
            expect (a != nullptr && c != nullptr);

            if (a == nullptr || c == nullptr)
                return;

            expectEquals (a->getY(), c->getY(), "all three fit on one line at 600");
            const auto firstTwo = a->getWidth() + wide.at ("root/children/1")->getWidth() + 12;
            const auto lineHeight = a->getHeight();

            // Room for the first two and a gap, not for the third as well.
            LtHarness narrow ("root = Stack([" + kids + "], \"row\", \"m\", \"start\", \"start\", true)\n", firstTwo + 4);
            a = narrow.at ("root/children/0");
            auto* b = narrow.at ("root/children/1");
            c = narrow.at ("root/children/2");
            expect (a != nullptr && b != nullptr && c != nullptr);

            if (a != nullptr && b != nullptr && c != nullptr)
            {
                expectEquals (a->getY(), b->getY(), "two share the first line");
                expectEquals (c->getX(), 0, "the third starts a new line at the left");
                expectEquals (c->getY() - a->getBottom(), 12, "one row gap below");
                auto* root = narrow.at ("root");
                expectEquals (root->getHeight(), lineHeight * 2 + 12, "the Stack's preferred height covers both lines and the gap");
            }

            LtHarness nowrap ("root = Stack([" + kids + "], \"row\", \"m\")\n", firstTwo + 4);
            a = nowrap.at ("root/children/0");
            c = nowrap.at ("root/children/2");

            if (a != nullptr && c != nullptr)
                expectEquals (a->getY(), c->getY(), "without wrap they share a line (and shrink)");
        }

        beginTest ("TextContent(\"Hi\", \"large\") shows Hi in the large font");
        {
            auto sizeOf = [] (const char* size)
            {
                LtHarness h (juce::String ("root = TextContent(\"Hi\", \"") + size + "\")\n");
                auto* root = h.at ("root");
                struct Result { juce::String text; float points = 0; bool bold = false; int height = 0; } r;

                if (root != nullptr)
                {
                    const auto labels = ltLabels (*root);

                    if (labels.size() == 1)
                    {
                        r.text = labels[0]->getText();
                        r.points = labels[0]->getFont().getHeightInPoints();
                        r.bold = labels[0]->getFont().isBold();
                    }

                    r.height = root->getHeight();
                }

                return r;
            };

            const auto large = sizeOf ("large");
            expectEquals (large.text, juce::String ("Hi"));
            expectWithinAbsoluteError (large.points, 18.0f, 0.5f);
            expect (! large.bold);
            expectWithinAbsoluteError (sizeOf ("default").points, 16.0f, 0.5f);
            expectWithinAbsoluteError (sizeOf ("small").points, 14.0f, 0.5f);

            const auto smallHeavy = sizeOf ("small-heavy");
            expectWithinAbsoluteError (smallHeavy.points, 14.0f, 0.5f);
            expect (smallHeavy.bold, "heavy is bold");
            const auto largeHeavy = sizeOf ("large-heavy");
            expectWithinAbsoluteError (largeHeavy.points, 18.0f, 0.5f);
            expect (largeHeavy.bold);

            expectEquals (large.height, 27, "one line of 18 px at line-height 1.5");
            expectEquals (sizeOf ("default").height, 24);
            expectEquals (sizeOf ("small").height, 21);
        }

        beginTest ("CardHeader(\"T\", \"S\") shows both; the subtitle is optional");
        {
            LtHarness both ("root = CardHeader(\"T\", \"S\")\n");
            auto* root = both.at ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                expectEquals (ltTexts (*root), juce::String ("T|S"));
                const auto labels = ltLabels (*root);
                expectWithinAbsoluteError (labels[0]->getFont().getHeightInPoints(), 18.0f, 0.5f);
                expectWithinAbsoluteError (labels[1]->getFont().getHeightInPoints(), 16.0f, 0.5f);
                // 18 px at 1.25 = 22.5 -> 23, gap xs 6, 16 px at 1.5 = 24, margin-bottom 2xs 4.
                expectEquals (root->getHeight(), 23 + 6 + 24 + 4);
            }

            LtHarness titleOnly ("root = CardHeader(\"T\")\n");

            if (auto* r = titleOnly.at ("root"))
            {
                expectEquals (ltTexts (*r), juce::String ("T"));
                expectEquals (r->getHeight(), 23 + 4);
            }
        }

        beginTest ("Label and InlineHeader show their text");
        {
            LtHarness label ("root = Label(\"Name\")\n");

            if (auto* r = label.at ("root"))
            {
                expectEquals (ltTexts (*r), juce::String ("Name"));
                expectWithinAbsoluteError (ltLabels (*r)[0]->getFont().getHeightInPoints(), 16.0f, 0.5f);
                expectEquals (r->getHeight(), 24);
            }

            LtHarness header ("root = InlineHeader(\"Heading\", \"About it\")\n");

            if (auto* r = header.at ("root"))
            {
                expectEquals (ltTexts (*r), juce::String ("Heading|About it"));
                const auto labels = ltLabels (*r);
                expect (labels[0]->getFont().isBold() && ! labels[1]->getFont().isBold(), "the heading is heavy");
                expectEquals (r->getHeight(), 24 + 2 + 24);   // gap 3xs
            }

            LtHarness headingOnly ("root = InlineHeader(\"Heading\")\n");

            if (auto* r = headingOnly.at ("root"))
                expectEquals (r->getHeight(), 24);
        }

        beginTest ("text wraps: a narrower panel is taller, and the preferred height is the wrapped height");
        {
            const juce::String text = "the quick brown fox jumps over the lazy dog and keeps on running far away";
            LtHarness wide ("root = TextContent(\"" + text + "\")\n", 800);
            LtHarness narrow ("root = TextContent(\"" + text + "\")\n", 200);
            auto* w = wide.at ("root");
            auto* n = narrow.at ("root");
            expect (w != nullptr && n != nullptr);

            if (w != nullptr && n != nullptr)
            {
                expectEquals (w->getHeight(), 24, "one line at 800");
                expect (n->getHeight() > 24 * 2 - 1, "several lines at 200: " + juce::String (n->getHeight()));
                expectEquals (n->getPreferredHeight (n->getWidth()), n->getHeight());
                expect (n->getPreferredHeight (100) > n->getPreferredHeight (200), "narrower asks for more");
                expectEquals (n->getPreferredWidth (50), 50, "a long text is as wide as it is allowed to be");
                expect (w->getPreferredWidth (10000) < 800, "a short text is only as wide as it is");
            }
        }

        beginTest ("a column Stack's height is its children plus the gaps (stretch fills the width)");
        {
            LtHarness h ("root = Stack([Label(\"One\"), Label(\"Two\"), Label(\"Three\")])\n");
            auto* root = h.at ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                expectEquals (root->getHeight(), 24 * 3 + 12 * 2);
                expectEquals (root->getPreferredHeight (root->getWidth()), root->getHeight());

                for (int i = 0; i < 3; ++i)
                {
                    auto* c = h.at (("root/children/" + juce::String (i)).toRawUTF8());
                    expect (c != nullptr && c->getX() == 0 && c->getWidth() == root->getWidth(), "stretched");
                    expectEquals (c->getY(), i * 36);
                }
            }
        }

        beginTest ("align and justify place children as the reference CSS does");
        {
            LtHarness center ("root = Stack([Label(\"One\")], \"column\", \"m\", \"center\")\n");
            auto* c = center.at ("root/children/0");
            auto* root = center.at ("root");

            if (c != nullptr && root != nullptr)
                expectEquals (c->getX(), (root->getWidth() - c->getWidth()) / 2, "centred across");

            LtHarness end ("root = Stack([Label(\"One\")], \"column\", \"m\", \"end\")\n");
            c = end.at ("root/children/0");
            root = end.at ("root");

            if (c != nullptr && root != nullptr)
                expectEquals (c->getRight(), root->getWidth(), "pushed to the end");

            LtHarness between ("root = Stack([Label(\"One\"), Label(\"Two\"), Label(\"Three\")], \"row\", \"m\", \"start\", \"between\")\n");
            auto* first = between.at ("root/children/0");
            auto* last = between.at ("root/children/2");
            root = between.at ("root");

            if (first != nullptr && last != nullptr && root != nullptr)
            {
                expectEquals (first->getX(), 0);
                expect (std::abs (last->getRight() - root->getWidth()) <= 1, "last at the far edge: " + juce::String (last->getRight()));
            }

            LtHarness evenly ("root = Stack([Label(\"One\"), Label(\"Two\")], \"row\", \"none\", \"start\", \"evenly\")\n");
            first = evenly.at ("root/children/0");
            last = evenly.at ("root/children/1");
            root = evenly.at ("root");

            if (first != nullptr && last != nullptr && root != nullptr)
            {
                const auto left = first->getX();
                const auto middle = last->getX() - first->getRight();
                const auto right = root->getWidth() - last->getRight();
                expect (std::abs (left - middle) <= 1 && std::abs (middle - right) <= 1,
                        "equal spaces: " + juce::String (left) + " " + juce::String (middle) + " " + juce::String (right));
            }

            LtHarness centerRow ("root = Stack([Label(\"One\"), TextContent(\"Two lines\\nsecond\")], \"row\", \"m\", \"center\")\n");
            first = centerRow.at ("root/children/0");
            last = centerRow.at ("root/children/1");

            if (first != nullptr && last != nullptr)
                expectEquals (first->getY() - 0, (last->getHeight() - first->getHeight()) / 2, "vertically centred in the row");
        }

        beginTest ("Separator is a 1 px line, horizontal or vertical");
        {
            LtHarness h ("root = Stack([Label(\"A\"), Separator(), Label(\"B\")])\n");
            auto* sep = h.at ("root/children/1");
            auto* root = h.at ("root");
            expect (sep != nullptr && root != nullptr);

            if (sep != nullptr && root != nullptr)
            {
                expectEquals (sep->getHeight(), 1);
                expectEquals (sep->getWidth(), root->getWidth());
            }

            LtHarness v ("root = Stack([Label(\"A\"), Separator(\"vertical\"), Label(\"B\")], \"row\")\n");
            sep = v.at ("root/children/1");
            auto* a = v.at ("root/children/0");

            if (sep != nullptr && a != nullptr)
            {
                expectEquals (sep->getWidth(), 1);
                expectEquals (sep->getHeight(), a->getHeight(), "a vertical separator fills the row's height");
            }
        }

        beginTest ("JUCE child order equals slot order, even when a child arrives late");
        {
            // `late` is defined after the root, so it is built after its neighbours but belongs between them.
            auto registry = ltRegistry();
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 300);
            panel.push ("root = Stack([TextContent(\"A\"), late, TextContent(\"C\")])\n");
            panel.flushForTesting();
            panel.push ("late = TextContent(\"B\")\n");
            panel.end();
            panel.flushForTesting();
            auto* root = panel.reconciler().find ("root");
            expect (root != nullptr);

            if (root != nullptr)
            {
                expectEquals (root->getNumChildComponents(), 3);
                juce::StringArray order;
                int lastY = -1;
                bool ascending = true;

                for (int i = 0; i < root->getNumChildComponents(); ++i)
                {
                    order.add (ltTexts (*root->getChildComponent (i)));
                    ascending = ascending && root->getChildComponent (i)->getY() > lastY;
                    lastY = root->getChildComponent (i)->getY();
                }

                expectEquals (order.joinIntoString (","), juce::String ("A,B,C"));
                expect (ascending, "and they are placed top to bottom in that order");
            }
        }

        beginTest ("text streams in character by character into the same Label object");
        {
            const juce::String program = "root = TextContent(\"Hello streaming world\", \"large\")\n";
            auto registry = ltRegistry();
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 300);

            render::RenderedComponent* component = nullptr;
            juce::Label* label = nullptr;
            int observed = 0;

            for (int i = 0; i < program.length(); ++i)
            {
                panel.push (program.substring (i, i + 1));
                panel.flushForTesting();
                auto* now = panel.reconciler().find ("root");

                if (now == nullptr)
                    continue;

                const auto labels = ltLabels (*now);
                expectEquals (labels.size(), 1);

                if (component == nullptr)
                {
                    component = now;
                    label = labels.size() == 1 ? labels[0] : nullptr;
                }

                expect (now == component, "the same component at char " + juce::String (i));
                expect (labels.size() == 1 && labels[0] == label, "the same Label at char " + juce::String (i));
                ++observed;
            }

            panel.end();
            panel.flushForTesting();
            expect (observed > 10, "the component was there while text arrived: " + juce::String (observed));
            expect (label != nullptr && label->getText() == "Hello streaming world", "final text");
        }

        beginTest ("m3-rulings.md Ruling 12: a size change outside a pass reaches the Viewport");
        {
            auto registry = ltRegistry();
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (120, 100);
            panel.push ("root = Stack([TextContent(\"short\")])\n");
            panel.end();
            panel.flushForTesting();
            auto* root = panel.reconciler().find ("root");
            auto* text = panel.reconciler().find ("root/children/0");
            expect (root != nullptr && text != nullptr);

            if (root != nullptr && text != nullptr)
            {
                auto* viewport = dynamic_cast<juce::Viewport*> (root->getParentComponent()->getParentComponent());
                expect (viewport != nullptr && viewport->getViewedComponent() == root);
                const auto before = root->getHeight();

                auto* props = new juce::DynamicObject();
                props->setProperty ("text", "a much longer line of text that must wrap several times in a narrow panel");
                render::ComponentProps cp;
                cp.props = juce::var (props);
                text->update (cp, render::RenderContext{});
                text->invalidatePreferredSize();

                expect (root->getHeight() > before, "root grew: " + juce::String (root->getHeight()) + " vs " + juce::String (before));
                expectEquals (viewport->getViewedComponent()->getHeight(), root->getHeight());
                expect (text->getBottom() <= root->getHeight(), "the text fits in the root");
            }
        }

        beginTest ("m3-rulings.md Ruling 12: a pass that updates N texts lays the root out once");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            registry.add ({ "Counter",
                            juce::JSON::parse (R"({"type":"object","properties":{"children":{"type":"array","items":{}}},"required":["children"]})"),
                            "A counting column", { "children" }, [] { return std::make_unique<LtCountingRoot>(); } });
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (150, 600);
            juce::String kids, longer;

            for (int i = 0; i < 8; ++i)
            {
                kids += juce::String (i > 0 ? "," : "") + "TextContent(\"x\")";
                longer += juce::String (i > 0 ? "," : "") + "TextContent(\"words that will wrap onto several lines here\")";
            }

            panel.push ("root = Counter([" + kids + "])\n");
            panel.end();
            panel.flushForTesting();
            ltRootLayouts = 0;
            panel.applyPatch ("root = Counter([" + longer + "])\n");
            panel.flushForTesting();
            expectEquals (ltRootLayouts, 1, "one root layout for the whole pass");
            auto* root = panel.reconciler().find ("root");
            expect (root != nullptr && root->getHeight() > 8 * 24, "and the root grew");
        }

        // Milestone 5 (Task 2.4 fix round 1, m5-rulings-markdown.md Ruling M7): TextContent is Markdown whatever its newlines, as in the
        // reference (TextContentWrapper.tsx:56-74: remark-gfm + remark-breaks). The M3 expectation counted every line break as a line
        // ("a\n\nb" was 3 lines). Markdown makes "a\n\nb" two paragraphs, drops a leading or trailing blank line, and keeps a single
        // newline as a hard break (remark-breaks). The arrives-with-its-text and every-glyph-is-drawn checks are kept, now read from the
        // Markdown view (the label no longer paints under it).
        beginTest ("Fix round 1: blank lines are measured and drawn (Markdown heights, no truncation)");
        {
            struct Blank { juce::String text; int lines; };
            const Blank cases[] = { { "a\n\nb", 2 }, { "\na", 1 }, { "a\n", 1 }, { "a\n\n\nb", 2 }, { "a\r\nb", 2 }, { "a\r\n\r\nb", 2 }, { "a\n\n", 1 } };

            for (const auto& c : cases)
            {
                const auto& text = c.text;
                auto registry = ltRegistry();
                LtTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (300, 600);
                panel.push ("root = TextContent(\"" + text.replace ("\r", "\\r").replace ("\n", "\\n") + "\")\n");
                panel.end();
                panel.flushForTesting();
                auto* root = panel.reconciler().find ("root");
                const auto name = text.replace ("\r", "\\r").replace ("\n", "\\n");
                expect (root != nullptr, name);

                if (root == nullptr)
                    continue;

                const auto labels = ltLabels (*root);
                expectEquals (labels.size(), 1);

                if (labels.size() != 1)
                    continue;

                auto* label = labels[0];
                expectEquals (label->getText(), text, name + " arrives with its line breaks");

                render::markdown::MdTextView* view = nullptr;

                for (auto* child : label->getChildren())
                    if (auto* v = dynamic_cast<render::markdown::MdTextView*> (child))
                        view = v;

                expect (view != nullptr, name + ": drawn by the Markdown view");

                if (view == nullptr)
                    continue;

                int shown = 0, wanted = 0;

                for (auto ch : view->plainText())
                    if (! juce::CharacterFunctions::isWhitespace (ch))
                        ++shown;

                for (auto ch : text)
                    if (! juce::CharacterFunctions::isWhitespace (ch))
                        ++wanted;

                expectEquals (shown, wanted, name + ": every glyph is drawn");
                const auto lineHeight = (int) std::ceil (label->getFont().getHeight());
                expect (root->getHeight() >= c.lines * lineHeight,
                        name + ": height " + juce::String (root->getHeight()) + " covers " + juce::String (c.lines) + " lines");
                expect (root->getHeight() >= view->heightFor (label->getWidth()), name + ": the root covers the view's own height");

                if (c.lines == 1)
                    expect (root->getHeight() < 2 * lineHeight, name + ": a blank edge adds no line");
            }

            // Exactly the Markdown line count, not a minimum: one line is `one`; a hard break adds one line box; a paragraph break adds
            // a line box and the 18 px paragraph gap (MdLayout.cpp:248). So paragraphs cannot gain or lose a line unnoticed.
            const auto heightOf = [&] (const juce::String& text)
            {
                auto registry = ltRegistry();
                LtTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (300, 600);
                panel.push ("root = TextContent(\"" + text.replace ("\r", "\\r").replace ("\n", "\\n") + "\")\n");
                panel.end();
                panel.flushForTesting();
                auto* root = panel.reconciler().find ("root");
                return root != nullptr ? root->getHeight() : -1;
            };

            const auto one = heightOf ("a");
            const auto box = heightOf ("a\r\nb") - one;
            expect (one > 0 && box > 0, "a hard break adds one line box");

            for (const char* text : { "a\n\nb", "a\n\n\nb", "a\r\n\r\nb" })
                expectEquals (heightOf (text), one + box + 18, "two paragraphs: " + juce::String (text).replace ("\r", "\\r").replace ("\n", "\\n"));

            for (const char* text : { "\na", "a\n", "a\n\n" })
                expectEquals (heightOf (text), one, "one line: " + juce::String (text).replace ("\n", "\\n"));
        }

        beginTest ("Fix round 1: a child moved to another Stack is not moved by the old one");
        {
            auto registry = ltRegistry();
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 600);
            panel.push ("kid = TextContent(\"moving\")\nroot = Stack([Stack([kid], \"column\", \"none\", \"start\"), Stack([TextContent(\"x\")])])\n");
            panel.end();
            panel.flushForTesting();
            auto* kid = panel.reconciler().find ("kid");
            auto* a = panel.reconciler().find ("root/children/0");
            auto* b = panel.reconciler().find ("root/children/1");
            expect (kid != nullptr && a != nullptr && b != nullptr);

            if (kid == nullptr || a == nullptr || b == nullptr)
                return;

            expect (kid->getParentComponent() == a, "starts in A");
            // Move it, then lay A out before A's own slot update would run.
            b->addAndMakeVisible (*kid);
            kid->setBounds (7, 9, 50, 20);
            a->resized();
            expect (kid->getParentComponent() == b);
            expect (kid->getBounds() == juce::Rectangle<int> (7, 9, 50, 20), "A left it alone: " + kid->getBounds().toString());
        }

        beginTest ("a streaming text that wraps makes its enclosing Stack grow");
        {
            auto registry = ltRegistry();
            LtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (120, 300);
            panel.push ("root = Stack([TextContent(\"short\"), TextContent(\"x\")])\n");
            panel.end();
            panel.flushForTesting();
            auto* root = panel.reconciler().find ("root");
            auto* second = panel.reconciler().find ("root/children/1");
            expect (root != nullptr && second != nullptr);

            if (root != nullptr && second != nullptr)
            {
                const auto before = root->getHeight();
                panel.applyPatch ("root = Stack([TextContent(\"short\"), TextContent(\"a much longer line of text that must wrap in a narrow panel\")])\n");
                panel.flushForTesting();
                expect (panel.reconciler().find ("root/children/1") == second, "same component");
                expect (root->getHeight() > before, "the stack is taller: " + juce::String (root->getHeight()) + " vs " + juce::String (before));
                expect (second->getBottom() <= root->getHeight(), "and the child fits in it");
            }
        }

        beginTest ("TextContent shows a bound number as JS text (5, not 5.0) and NaN as NaN, with no int cast of NaN");
        {
            const auto shown = [this] (const juce::String& program)
            {
                LtHarness h (program);
                auto* root = h.at ("root");
                expect (root != nullptr, "root exists for " + program);
                return root != nullptr ? ltTexts (*root) : juce::String ("<no root>");
            };

            expectEquals (shown ("$count = 5\nroot = TextContent($count)\n"), juce::String ("5"));

            // The evaluator never produces NaN (toNumber), but a host or third-party writer can put one in the
            // store; update() must not cast it to int. Drive the component directly with a NaN prop.
            auto registry = ltRegistry();
            const auto* def = registry.find ("TextContent", ltEmbeddedLibrary());
            expect (def != nullptr);

            if (def != nullptr)
            {
                auto text = def->create();
                auto* props = new juce::DynamicObject();
                props->setProperty ("text", juce::var (std::nan ("")));
                text->update ({ juce::var (props), {} }, {});
                expectEquals (ltTexts (*text), juce::String ("NaN"));
            }

            expectEquals (shown ("$x = 0.25\nroot = Label($x)\n"), juce::String ("0.25"));
        }

        // Final review I2: deciding which children take a gap must not measure them again. Measuring one nested row Stack
        // measured each child twice, so the leaf's width was measured 2^depth times; it must grow linearly with depth.
        beginTest ("nested Stacks measure their leaf a number of times linear in the depth");
        {
            auto registry = ltRegistry();
            registry.add ({ "Leaf", juce::JSON::parse (R"({"type":"object","properties":{"label":{"type":"string"}},"required":["label"]})"),
                            "Leaf", {}, [] { return std::make_unique<LtLeaf>(); } });
            std::vector<int> heights, widths;

            for (int depth = 1; depth <= 6; ++depth)
            {
                LtTools tools;
                render::Panel panel (registry, {}, tools);
                panel.setSize (400, 600);
                panel.push (ltNestedRows (depth));
                panel.end();
                panel.flushForTesting();
                auto* root = panel.reconciler().find ("root");

                if (root == nullptr)
                    return expect (false, "the nested program renders");

                ltLeafWidths = 0;
                root->getPreferredHeight (400);
                heights.push_back (std::exchange (ltLeafWidths, 0));
                root->getPreferredWidth (400);
                widths.push_back (std::exchange (ltLeafWidths, 0));
                logMessage ("depth " + juce::String (depth) + ": leaf widths measured " + juce::String (heights.back())
                            + " (preferred height), " + juce::String (widths.back()) + " (preferred width)");
            }

            for (int depth = 1; depth <= 6; ++depth)
            {
                expect (heights[(size_t) depth - 1] <= depth * heights[0], "height at depth " + juce::String (depth) + ": "
                        + juce::String (heights[(size_t) depth - 1]) + " > " + juce::String (depth) + " x " + juce::String (heights[0]));
                expect (widths[(size_t) depth - 1] <= depth * widths[0], "width at depth " + juce::String (depth) + ": "
                        + juce::String (widths[(size_t) depth - 1]) + " > " + juce::String (depth) + " x " + juce::String (widths[0]));
            }
        }
    }
};

static LayoutTextTests layoutTextTests;
