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
