#include "FormTestHarness.h"

using namespace openui;
using namespace openui::formtest;

// MOO-950: TextContent, InlineHeader and OptionCards draw Markdown through MarkdownView. Heights follow the
// reference stylesheet (textContentWrapper.css): body line 24, heading-xs line 20, heading + p 8, p + list 8,
// li 8, ul 24, p + p 18.

namespace
{
    /** `text` as an OpenUI Lang string literal. */
    juce::String mdLiteral (const juce::String& text)
    {
        return "\"" + text.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("\n", "\\n") + "\"";
    }

    render::MarkdownView* mdView (juce::Component* c, int index = 0)
    {
        if (c == nullptr)
            return nullptr;

        juce::Array<render::MarkdownView*> found;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* v = dynamic_cast<render::MarkdownView*> (child))
                    found.add (v);

                walk (*child);
            }
        };

        walk (*c);
        return found[index];
    }

    juce::MouseEvent mdClick (juce::Component& c, juce::Point<float> p)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        return juce::MouseEvent (source, p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                 juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false);
    }

    const char* const mdStreamed =
        "Pads keep their state while the reply streams.\n"
        "\n"
        "## Changes\n"
        "\n"
        "- **swing** on the sequencer, see [the guide](https://openui.com/guide)\n"
        "- a `cutoff` knob on every pad\n"
        "  - nested ~~old~~ new\n"
        "\n"
        "| Pad | Level |\n"
        "|:----|------:|\n"
        "| 1   | -6 dB |\n"
        "\n"
        "```\n"
        "pad3_cutoff = 0.5\n"
        "```\n"
        "\n"
        "> Ready for $$-14$$ LUFS.\n";
}

struct MarkdownRenderTests : juce::UnitTest
{
    MarkdownRenderTests() : juce::UnitTest ("Markdown rendering", "render") {}

    void runTest() override
    {
        beginTest ("TextContent draws full Markdown: a heading, then a paragraph 8 px below it");
        {
            FmHarness h;
            h.load ("root = TextContent(" + mdLiteral ("# Title\n\nSome **bold** text") + ")\n");
            auto* view = mdView (h.at ("root"));
            expect (view != nullptr);

            if (view != nullptr)
            {
                expectEquals (lang::markdownTreeText (view->document()),
                              juce::String ("heading 1\n  text \"Title\"\nparagraph\n  text \"Some \"\n  strong\n    text \"bold\"\n  text \" text\""));
                expectEquals (view->plainText(), juce::String ("Title\nSome bold text"));
                expectEquals (h.at ("root")->getHeight(), 20 + 8 + 24);
            }
        }

        beginTest ("block spacing collapses as the reference CSS does: p, list, p");
        {
            FmHarness h;
            h.load ("root = TextContent(" + mdLiteral ("One\n\n- a\n- b\n\nTwo") + ")\n");

            if (auto* root = h.at ("root"))
                expectEquals (root->getHeight(), 24 + 8 + 24 + 8 + 24 + 24 + 24, "p, 8, li, 8, li, ul 24, p");
        }

        beginTest ("a link click runs @OpenUrl: the host gets open_url with the destination; a click beside it does nothing");
        {
            FmHarness h;
            h.load ("root = TextContent(" + mdLiteral ("Read [the guide](https://openui.com/guide) now") + ")\n");
            auto* view = mdView (h.at ("root"));
            expect (view != nullptr);

            if (view != nullptr)
            {
                const auto areas = view->linkAreas();
                expectEquals ((int) areas.size(), 1);

                if (areas.size() == 1)
                {
                    expectEquals (areas[0].url, juce::String ("https://openui.com/guide"));
                    expectEquals (areas[0].text, juce::String ("the guide"));

                    view->mouseUp (mdClick (*view, { areas[0].area.getRight() + 40.0f, areas[0].area.getCentreY() }));
                    expect (h.events.empty(), "no event for a click on plain text");

                    view->mouseUp (mdClick (*view, areas[0].area.getCentre()));
                    expectEquals ((int) h.events.size(), 1);

                    if (h.events.size() == 1)
                    {
                        expectEquals (h.events[0].type, juce::String ("open_url"));
                        expectEquals (h.events[0].params["url"].toString(), juce::String ("https://openui.com/guide"));
                    }
                }
            }
        }

        beginTest ("InlineHeader: inline Markdown, blocks flattened into one line, heights as before");
        {
            FmHarness h;
            h.load ("root = InlineHeader(" + mdLiteral ("**Bold** heading") + ", " + mdLiteral ("Line one\n\nLine two") + ")\n");
            auto* heading = mdView (h.at ("root"), 0);
            auto* description = mdView (h.at ("root"), 1);
            expect (heading != nullptr && description != nullptr);

            if (heading != nullptr && description != nullptr)
            {
                expectEquals (heading->plainText(), juce::String ("Bold heading"));
                expectEquals (description->plainText(), juce::String ("Line one Line two"));
                expectEquals (h.at ("root")->getHeight(), 24 + 2 + 24);
            }
        }

        beginTest ("OptionCard: title and subtitle are inline Markdown; the screen reader hears the text; the card keeps its height");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [o])\n"
                    "o = OptionCards(\"o\", \"single\", [OptionCard(\"a\", " + mdLiteral ("**Big** pick") + ", " + mdLiteral ("see `code`") + ")])\n");
            auto* pill = fmFind<juce::Button> (h.at ("o"));
            expect (pill != nullptr);

            if (pill != nullptr)
            {
                auto* title = mdView (pill, 0);
                auto* subtitle = mdView (pill, 1);
                expect (title != nullptr && subtitle != nullptr);

                if (title != nullptr && subtitle != nullptr)
                {
                    expectEquals (lang::markdownTreeText (title->document()), juce::String ("paragraph\n  strong\n    text \"Big\"\n  text \" pick\""));
                    expectEquals (subtitle->plainText(), juce::String ("see code"));
                    bool self = true, children = true;
                    title->getInterceptsMouseClicks (self, children);
                    expect (! self, "the card takes the click");
                }

                expectEquals (pill->getTitle(), juce::String ("Big pick"));
                expectEquals (pill->getHeight(), 2 + 2 * 10 + 24 + 2 + 21, "border, padding, one title line, gap, one subtitle line");
                fmClick (h, pill);
                expectEquals (fmField (h.formState ("f"), "f", "o")["value"].toString(), juce::String ("a"), "a click still chooses the card");
            }
        }

        beginTest ("streamed one character at a time: the same view throughout, finished blocks stay still, and the end equals a one-shot parse");
        {
            const juce::String markdown { juce::CharPointer_UTF8 (mdStreamed) };
            const auto program = "root = TextContent(" + mdLiteral (markdown) + ")\n";
            const auto oneShot = lang::parseMarkdown (markdown, lang::MarkdownProfile::fullText);

            FmHarness once;
            once.load (program);
            auto* onceView = mdView (once.at ("root"));
            expect (onceView != nullptr && onceView->document() == oneShot, "one-shot render shows the one-shot parse");

            FmHarness h;
            render::MarkdownView* first = nullptr;
            int steps = 0, moved = 0, shaken = 0;

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();
                auto* view = mdView (h.at ("root"));

                if (view == nullptr)
                    continue;

                ++steps;
                first = first == nullptr ? view : first;
                moved += view == first ? 0 : 1;

                // Every block but the last (which may still grow) is already what the finished reply shows.
                const auto& blocks = view->document().blocks;

                for (size_t b = 0; b + 1 < blocks.size(); ++b)
                    if (b >= oneShot.blocks.size() || ! (blocks[b] == oneShot.blocks[b]))
                    {
                        ++shaken;
                        break;
                    }
            }

            h.panel.end();
            h.panel.flushForTesting();
            auto* last = mdView (h.at ("root"));
            logMessage ("markdown stream: " + juce::String (steps) + " steps, " + juce::String (moved) + " new views, "
                        + juce::String (shaken) + " steps with a finished block that changed");
            expect (steps > 100, "the text was on screen while it streamed");
            expectEquals (moved, 0, "one MarkdownView for the whole stream");
            expectEquals (shaken, 0, "finished blocks stay still");
            expect (last == first && last != nullptr && last->document() == oneShot, "the streamed end equals the one-shot parse");

            if (last != nullptr && onceView != nullptr)
                expectEquals (h.at ("root")->getHeight(), once.at ("root")->getHeight(), "and is as tall");
        }
    }
};

static MarkdownRenderTests markdownRenderTests;
