#include "../FormTestHarness.h"
#include "../SnapshotCompare.h"
#include <openui_juce/components/markdown/MdLayout.h>

using namespace openui;
using namespace openui::formtest;
using openui::render::markdown::MarkdownView;

// Milestone 5 task 2.3 (MOO-950): the MarkDownRenderer component. It keeps its instance, its code block children and the
// panel's scroll position through re-parses (R10), follows a theme switch in the layout it caches (JIVE lesson 1), and runs a
// link click through the action path a Button's OpenUrl uses. No window is opened and no URL is ever opened: a link test reads
// the event the Panel was given.

namespace
{
    // The program text of a document with a heading, a link, inline code, a list and a fenced block. `\n` is written twice
    // on purpose: the OpenUI string holds the two characters backslash and n, which the parser turns into a newline.
    const juce::String mdDoc ("# Title\\n\\nSome **bold** text with `code` and [a link](https://example.com/a).\\n\\n"
                              "- one\\n- two\\n\\n```cpp\\nint x = 1;\\n```\\n");

    juce::String mdProgram (const juce::String& body, const juce::String& variant = {})
    {
        return "root = Stack([md])\nmd = MarkDownRenderer(\"" + body + "\""
               + (variant.isEmpty() ? juce::String() : ", \"" + variant + "\"") + ")\n";
    }

    bool mdSameImage (const juce::Image& a, const juce::Image& b)
    {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
            return false;

        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return false;

        return true;
    }

    bool mdContains (const std::vector<juce::Colour>& all, juce::Colour c)
    {
        return std::find (all.begin(), all.end(), c) != all.end();
    }

    juce::Viewport* mdViewport (juce::Component& panel)
    {
        for (auto* child : panel.getChildren())
            if (auto* v = dynamic_cast<juce::Viewport*> (child))
                return v;

        return nullptr;
    }
}

struct MarkdownStillnessTests : juce::UnitTest
{
    MarkdownStillnessTests() : juce::UnitTest ("Markdown stillness", "render") {}

    void runTest() override
    {
        beginTest ("streamedLayoutEqualsOneShot: one character at a time ends on the one-shot picture");
        {
            const auto program = mdProgram (mdDoc);
            FmHarness once;
            once.load (program);
            const auto expected = tests::renderAt (once.panel, 420);

            FmHarness streamed;

            for (int i = 0; i < program.length(); ++i)
            {
                streamed.panel.push (program.substring (i, i + 1));
                streamed.panel.flushForTesting();
            }

            streamed.panel.end();
            streamed.panel.flushForTesting();
            const auto got = tests::renderAt (streamed.panel, 420);

            auto* view = dynamic_cast<MarkdownView*> (streamed.at ("md"));
            expect (view != nullptr, "md is a MarkDownRenderer");
            expect (mdSameImage (expected, got), "the streamed picture equals the one-shot picture");
            expect (view != nullptr && view->linkCount() == 1 && view->codeBlockCount() == 1, "one link and one code block");
        }

        beginTest ("instanceAndScrollSurvive1000Reparses: the renderer, its code block and the panel scroll stay put");
        {
            FmHarness h;
            juce::String longDoc = mdDoc;

            for (int i = 0; i < 40; ++i)
                longDoc << "Paragraph " << i << " of filler so the document is taller than the panel.\\n\\n";

            h.load (mdProgram (longDoc) + "note = \"x\"\n");
            h.panel.setSize (420, 300);   // shorter than the document, so the viewport has somewhere to scroll
            h.panel.flushForTesting();
            auto* md = h.at ("md");
            auto* view = dynamic_cast<MarkdownView*> (md);
            auto* viewport = mdViewport (h.panel);
            expect (view != nullptr && viewport != nullptr, "a MarkDownRenderer in a scrolling panel");

            if (view == nullptr || viewport == nullptr)
                return;

            viewport->setViewPosition (0, 120);
            expectEquals (viewport->getViewPositionY(), 120, "the panel scrolled");
            auto* code = view->codeBlock (0);
            expect (code != nullptr, "the fenced block is a child component");
            int moved = 0, rebuilt = 0, replacedCode = 0;
            const auto builds = h.panel.reconciler().builds();

            for (int i = 0; i < 1000; ++i)
            {
                h.patch ("note = \"" + juce::String (i) + "\"\n");
                moved += viewport->getViewPositionY() == 120 ? 0 : 1;
                rebuilt += h.at ("md") == md ? 0 : 1;
                replacedCode += view->codeBlock (0) == code ? 0 : 1;
            }

            expectEquals (moved, 0, "the scroll position never moved");
            expectEquals (rebuilt, 0, "the renderer was never replaced");
            expectEquals (replacedCode, 0, "the code block child was reused by index");
            expectEquals (h.panel.reconciler().builds(), builds, "no component was built by any re-parse");

            // A re-parse that does reach the renderer: the text grows on every pass.
            juce::String grown = longDoc;
            const auto updates = h.panel.reconciler().updates();
            moved = rebuilt = replacedCode = 0;

            for (int i = 0; i < 200; ++i)
            {
                grown << "more ";
                h.patch (mdProgram (grown).fromFirstOccurrenceOf ("md = ", true, false));
                moved += viewport->getViewPositionY() == 120 ? 0 : 1;
                rebuilt += h.at ("md") == md ? 0 : 1;
                replacedCode += view->codeBlock (0) == code ? 0 : 1;
            }

            expectEquals (moved, 0, "the scroll position held while the text changed");
            expectEquals (rebuilt, 0, "the renderer survived text changes");
            expectEquals (replacedCode, 0, "the code block survived text changes");
            expectGreaterThan (h.panel.reconciler().updates(), updates, "the renderer really was updated");
        }

        beginTest ("linkClickDispatchesAction: a click on a link sends open_url with its href, and opens nothing");
        {
            FmHarness h;
            h.load (mdProgram (mdDoc));
            tests::renderAt (h.panel, 420);
            auto* view = dynamic_cast<MarkdownView*> (h.at ("md"));
            expect (view != nullptr, "md is a MarkDownRenderer");

            if (view == nullptr)
                return;

            expectEquals (view->linkCount(), 1);
            expect (! view->clickLink (5), "an index with no link does nothing");
            expectEquals ((int) h.events.size(), 0, "no event yet");
            expect (view->clickLink (0), "the link was clicked");
            expectEquals ((int) h.events.size(), 1, "one event");

            if (h.events.empty())
                return;

            expectEquals (h.events[0].type, juce::String ("open_url"));
            expectEquals (h.events[0].params.getProperty ("url", {}).toString(), juce::String ("https://example.com/a"));
        }

        beginTest ("variantsUseThemeCorners: card and sunk pad 16 and round with the theme's large radius; clear paints nothing");
        {
            const auto& light = theme::tokensFor (theme::Theme::light);
            FmHarness h;
            h.load ("root = Stack([a, b, c])\n"
                    "a = MarkDownRenderer(\"x\")\n"
                    "b = MarkDownRenderer(\"x\", \"card\")\n"
                    "c = MarkDownRenderer(\"x\", \"sunk\")\n");
            auto* a = dynamic_cast<MarkdownView*> (h.at ("a"));
            auto* b = dynamic_cast<MarkdownView*> (h.at ("b"));
            auto* c = dynamic_cast<MarkdownView*> (h.at ("c"));
            expect (a != nullptr && b != nullptr && c != nullptr, "three renderers");

            if (a == nullptr || b == nullptr || c == nullptr)
                return;

            expectEquals (a->padding(), 0);
            expectEquals (b->padding(), 16);
            expectEquals (c->padding(), 16);
            expectEquals (a->cornerRadius(), 0.0f);
            expectEquals (b->cornerRadius(), light.radiusLarge);
            expectEquals (c->cornerRadius(), light.radiusLarge);
            expect (a->fillColour().isTransparent(), "clear paints no fill");
            expect (! b->fillColour().isTransparent() && ! c->fillColour().isTransparent(), "card and sunk paint a fill");
            expect (b->fillColour() != c->fillColour(), "card and sunk differ");

            h.panel.setTheme (theme::Theme::dark);
            expectEquals (b->cornerRadius(), theme::tokensFor (theme::Theme::dark).radiusLarge, "the corner follows the theme");

            // What is painted, not what the accessors say: the corner pixel is outside the rounded fill, a pixel in the padding
            // margin is the fill, and a clear view paints nothing at either.
            h.panel.setTheme (theme::Theme::light);
            tests::renderAt (h.panel, 420);

            const auto probe = [this] (juce::Component* comp, const juce::String& what, bool filled, juce::Colour fill)
            {
                const auto image = comp->createComponentSnapshot (comp->getLocalBounds(), false, 1.0f);
                const auto corner = image.getPixelAt (0, 0), margin = image.getPixelAt (image.getWidth() - 3, image.getHeight() / 2);
                expect (corner.getAlpha() == 0, what + ": the corner pixel is outside the rounded fill");

                if (filled)
                {
                    expect (margin.getAlpha() == 255 && margin.withAlpha ((juce::uint8) 255) == fill.withAlpha ((juce::uint8) 255),
                            what + ": the margin pixel is the fill colour");
                }
                else
                    expect (margin.getAlpha() == 0, what + ": a clear view paints nothing in the margin");
            };

            probe (h.at ("a"), "clear", false, {});
            probe (h.at ("b"), "card", true, b->fillColour());
            probe (h.at ("c"), "sunk", true, c->fillColour());
        }

        beginTest ("hostLookKeepsTextReadable: under a dark host look card and sunk text, links and fill stay readable");
        {
            juce::LookAndFeel_V4 darkHost (juce::LookAndFeel_V4::getDarkColourScheme());   // declared before the harness: outlives it
            FmHarness h;
            h.load ("root = Stack([b, c])\n"
                    "b = MarkDownRenderer(\"Some **bold** text and [a link](https://example.com/a).\", \"card\")\n"
                    "c = MarkDownRenderer(\"Some **bold** text and [a link](https://example.com/a).\", \"sunk\")\n");
            h.panel.setLookAndFeel (&darkHost);
            h.panel.flushForTesting();
            tests::renderAt (h.panel, 420);
            const auto bodyInk = darkHost.findColour (juce::Label::textColourId);

            for (const auto* name : { "b", "c" })
            {
                auto* view = dynamic_cast<MarkdownView*> (h.at (name));
                expect (view != nullptr, juce::String (name) + " is a MarkDownRenderer");

                if (view == nullptr)
                    continue;

                const auto fill = view->fillColour();
                const auto runs = view->textColours();
                expect (! runs.empty(), juce::String (name) + ": the view has text runs");
                expect (mdContains (runs, bodyInk), juce::String (name) + ": the body runs use the host's text colour");
                expectGreaterOrEqual (fmContrast (bodyInk, fill), 4.5, juce::String (name) + ": body ink reads on the fill");

                for (auto run : runs)
                    expectGreaterOrEqual (fmContrast (run, fill), 3.0, juce::String (name) + ": every run reads on the fill");
            }

            h.panel.setLookAndFeel (nullptr);
        }

        beginTest ("realClickPath: a mouse up on a link in a card dispatches, even after a preferred-height query at another width");
        {
            FmHarness h;
            h.load (mdProgram (mdDoc, "card"));
            tests::renderAt (h.panel, 420);
            auto* comp = h.at ("md");
            auto* view = dynamic_cast<MarkdownView*> (comp);
            auto* rendered = dynamic_cast<openui::render::RenderedComponent*> (comp);
            expect (view != nullptr && rendered != nullptr, "md is a MarkDownRenderer");

            if (view == nullptr || rendered == nullptr)
                return;

            expectEquals (view->padding(), 16);
            expectEquals (view->linkCount(), 1);
            const auto where = view->linkBounds (0).getCentre();
            expect (where.x > 16.0f && where.y > 16.0f, "the link rectangle is placed inside the padding");

            const auto up = [comp] (juce::Point<float> at, bool dragged)
            {
                auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto down = dragged ? at + juce::Point<float> (30.0f, 0.0f) : at;
                comp->mouseUp (juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                 comp, comp, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, dragged));
            };

            rendered->getPreferredHeight (180);   // the layout is now placed at another width; a click must not read that placement
            up ({ 3.0f, 3.0f }, false);
            expectEquals ((int) h.events.size(), 0, "a click in the padding opens nothing");
            up (where, true);
            expectEquals ((int) h.events.size(), 0, "a drag that ends on the link opens nothing");
            up (where, false);
            expectEquals ((int) h.events.size(), 1, "a click on the link sends one event");

            if (! h.events.empty())
            {
                expectEquals (h.events[0].type, juce::String ("open_url"));
                expectEquals (h.events[0].params.getProperty ("url", {}).toString(), juce::String ("https://example.com/a"));
            }
        }

        beginTest ("unchangedUpdateIsIdle: the same props again repaint nothing and lay nothing out, for every variant");
        {
            FmHarness h;
            h.load ("root = Stack([a, b])\na = MarkDownRenderer(\"x\")\nb = MarkDownRenderer(\"x\", \"card\")\n");
            tests::renderAt (h.panel, 420);

            for (const auto* name : { "a", "b" })
            {
                auto* comp = h.at (name);
                auto* view = dynamic_cast<MarkdownView*> (comp);
                auto* rendered = dynamic_cast<openui::render::RenderedComponent*> (comp);
                expect (view != nullptr && rendered != nullptr, juce::String (name) + " is a MarkDownRenderer");

                if (view == nullptr || rendered == nullptr)
                    continue;

                auto* props = new juce::DynamicObject();
                props->setProperty ("textMarkdown", "x");
                props->setProperty ("variant", juce::String (name) == "a" ? juce::String ("clear") : juce::String ("card"));
                const openui::render::ComponentProps next { juce::var (props), {} };
                rendered->update (next, openui::render::RenderContext{});
                const auto repaints = view->repaintRequests(), layouts = view->layoutsComputed();

                for (int i = 0; i < 20; ++i)
                    rendered->update (next, openui::render::RenderContext{});

                expectEquals (view->repaintRequests(), repaints, juce::String (name) + ": no repaint was asked for");
                expectEquals (view->layoutsComputed(), layouts, juce::String (name) + ": no layout was computed");
            }
        }

        beginTest ("themeSwitchRebuildsLaidOutText: the cached layout takes the dark link and ink, with the same instance and scroll");
        {
            const auto& light = theme::tokensFor (theme::Theme::light);
            const auto& dark = theme::tokensFor (theme::Theme::dark);
            FmHarness h;
            juce::String longDoc = mdDoc;

            for (int i = 0; i < 40; ++i)
                longDoc << "Paragraph " << i << " of filler so the document is taller than the panel.\\n\\n";

            h.load (mdProgram (longDoc));
            h.panel.setSize (420, 300);
            h.panel.flushForTesting();
            auto* md = h.at ("md");
            auto* view = dynamic_cast<MarkdownView*> (md);
            auto* viewport = mdViewport (h.panel);
            expect (view != nullptr && viewport != nullptr, "a MarkDownRenderer in a scrolling panel");

            if (view == nullptr || viewport == nullptr)
                return;

            viewport->setViewPosition (0, 90);
            const auto before = view->textColours();
            expect (mdContains (before, light.link), "light: the link run is the light link colour");
            expect (mdContains (before, light.ink), "light: a body run is the light ink");
            expect (light.link != dark.link && light.ink != dark.ink, "the two themes differ in the colours checked");

            h.panel.setTheme (theme::Theme::dark);
            h.panel.createComponentSnapshot (h.panel.getLocalBounds());   // a paint, without resizing the panel (that would reset the scroll)
            const auto after = view->textColours();
            expect (mdContains (after, dark.link), "dark: the link run is the dark link colour");
            expect (mdContains (after, dark.ink), "dark: a body run is the dark ink");
            expect (! mdContains (after, light.link), "no run keeps the light link colour");
            expect (! mdContains (after, light.ink), "no run keeps the light ink");
            expect (h.at ("md") == md, "the same instance");
            expectEquals (viewport->getViewPositionY(), 90, "the scroll position is unchanged");
        }
    }
};

static MarkdownStillnessTests markdownStillnessTests;
