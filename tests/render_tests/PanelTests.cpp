#include "FormTestHarness.h"
#include "GalleryCatalog.h"
#include <openui_juce/openui_juce.h>
#include <atomic>

using namespace openui;

namespace
{
    juce::var panelJson (const char* text)  { return juce::JSON::parse (juce::String::fromUTF8 (text)); }

    const char* panelStackSchema = R"({"type":"object","properties":{"children":{"type":"array","items":{}}},"required":["children"]})";
    const char* panelProbeSchema = R"({"type":"object","properties":{"label":{"type":"string"}},"required":["label"]})";
    const char* panelClickerSchema = R"({"type":"object","properties":{"label":{"type":"string"},"action":{"$ref":"#/$defs/ActionExpression"}},"required":["label"]})";

    std::function<void()> panelUpdateHook;   // run by every PanelProbe::update; tests set and clear it
    int panelTallHeight = 900;

    /** Wants focus (for rootRebuildKeepsFocus); remembers the streaming flag it was last built with. */
    struct PanelProbe : render::RenderedComponent
    {
        PanelProbe()  { setWantsKeyboardFocus (true); setSize (100, 20); }

        void update (const render::ComponentProps& p, const render::RenderContext& ctx) override
        {
            sawStreaming = ctx.streaming;
            action = p.props["action"];
            ++updates;

            if (panelUpdateHook)
                panelUpdateHook();
        }

        bool sawStreaming = false;
        int updates = 0;
        juce::var action;
    };

    struct PanelContainer : render::RenderedComponent
    {
        PanelContainer()  { setSize (300, 200); }
        void update (const render::ComponentProps&, const render::RenderContext&) override {}
    };

    /** Wants 900 whatever the width (m3-rulings.md Ruling 11). */
    struct PanelTall : PanelContainer
    {
        int getPreferredHeight (int) override  { return panelTallHeight; }
    };

    render::ComponentDef panelDef (const char* name, const char* schema, juce::StringArray slots,
                                   std::function<std::unique_ptr<render::RenderedComponent>()> create)
    {
        return { name, panelJson (schema), name, std::move (slots), std::move (create) };
    }

    render::ComponentRegistry panelRegistry()
    {
        render::ComponentRegistry r;
        r.add (panelDef ("Stack", panelStackSchema, { "children" }, [] { return std::make_unique<PanelContainer>(); }));
        r.add (panelDef ("Row", panelStackSchema, { "children" }, [] { return std::make_unique<PanelContainer>(); }));
        r.add (panelDef ("Tall", panelStackSchema, { "children" }, [] { return std::make_unique<PanelTall>(); }));
        r.add (panelDef ("Clicker", panelClickerSchema, {}, [] { return std::make_unique<PanelProbe>(); }));
        r.add (panelDef ("Probe", panelProbeSchema, {}, [] { return std::make_unique<PanelProbe>(); }));
        return r;
    }

    /** Counts calls; answers at once with `ok` or a tool error. */
    struct PanelTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return { "good", "fail" }; }

        void call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            ++calls;
            lang::ToolResult r;
            r.ok = tool == "good";
            r.data = panelJson (R"({"n": 1})");
            r.code = r.ok ? juce::String() : juce::String ("tool-error");
            r.message = r.ok ? juce::String() : juce::String ("boom");
            done (std::move (r));
        }

        int calls = 0;
    };

    struct PanelShownWindow
    {
        PanelShownWindow()
        {
            window.setBounds (100, 100, 300, 300);
            window.addToDesktop (juce::ComponentPeer::windowHasTitleBar);
            window.setVisible (true);
            window.toFront (true);
        }

        ~PanelShownWindow()
        {
            window.removeAllChildren();
            window.removeFromDesktop();
        }

        juce::Component window;
    };

    void panelPush (render::Panel& panel, const juce::String& text)
    {
        panel.push (text);
        panel.end();
        panel.flushForTesting();
    }

    PanelProbe* panelProbe (render::Panel& panel, const char* address)
    {
        return dynamic_cast<PanelProbe*> (panel.reconciler().find (address));
    }
}

struct PanelTests : juce::UnitTest
{
    PanelTests() : juce::UnitTest ("Panel", "render") {}

    void runTest() override
    {
        beginTest ("coalescesToOneReconcile");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);

            const juce::String program = "root = Stack([p])\np = Probe(\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\")\n";
            expect (program.length() >= 50, "at least 50 chunks");
            const auto before = panel.reconciler().passes();

            for (int i = 0; i < 50; ++i)
                panel.push (program.substring (i, i + 1));

            expectEquals (panel.reconciler().passes(), before);   // nothing reconciled yet
            panel.flushForTesting();
            expectEquals (panel.reconciler().passes(), before + 1);
            panel.flushForTesting();
            expectEquals (panel.reconciler().passes(), before + 1);   // clean: no second pass
        }

        beginTest ("diagnosticsMerged");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panelPush (panel, "root = Stack([p, p, bad])\np = Probe(\"x\")\nbad = Nope(\"y\")\nt = Query(\"fail\", {}, {})\n");

            const auto diagnostics = panel.diagnostics();
            juce::StringArray sources;

            for (auto& d : diagnostics)
                sources.add (d.code);

            const auto unknown = sources.indexOf ("unknown-component");
            const auto toolError = sources.indexOf ("tool-error");
            const auto duplicate = sources.indexOf ("duplicate-reference");
            expect (unknown >= 0 && toolError >= 0 && duplicate >= 0, "all three present: " + sources.joinIntoString (","));
            expect (unknown < toolError && toolError < duplicate, "order: errors, tool errors, reconciler: " + sources.joinIntoString (","));
        }

        beginTest ("streamingFlag");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            expect (! panel.isStreaming());
            panel.push ("root = Stack([p])\np = Probe(\"x\")\n");
            expect (panel.isStreaming(), "true after push");
            panel.flushForTesting();
            expect (panelProbe (panel, "p") != nullptr && panelProbe (panel, "p")->sawStreaming, "components built during the stream see it");
            panel.end();
            expect (! panel.isStreaming(), "false after end");

            panel.beginPatch();
            expect (panel.isStreaming(), "true after beginPatch");
            panel.endPatch();
            expect (! panel.isStreaming(), "false after endPatch");
        }

        beginTest ("contextChangeUpdatesOnce (m3-rulings.md Ruling 10)");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panel.push ("root = Stack([p])\np = Probe(\"x\")\n");
            panel.flushForTesting();
            auto* p = panelProbe (panel, "p");
            expect (p != nullptr && p->sawStreaming && p->updates == 1, "built while streaming");

            panel.end();
            panel.flushForTesting();
            expect (p != nullptr && ! p->sawStreaming, "last seen streaming == false");
            expectEquals (p->updates, 2);   // exactly one update for the flip

            panel.end();   // dirty again, nothing changed
            panel.flushForTesting();
            expectEquals (p->updates, 2);   // an unchanged context skips
        }

        beginTest ("actionErrorsInDiagnostics");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            auto spec = registry.librarySpec();
            spec.getProperty ("schema", {}).getDynamicObject()->setProperty ("functions",
                panelJson (R"({"Boom": {"params": {"properties": {}, "required": []}}})"));
            lang::FunctionMap fns { { "Boom", [] (const juce::Array<juce::var>&) -> juce::var { throw std::runtime_error ("boom"); } } };
            render::Panel panel (registry, spec, fns, tools);
            panelPush (panel, "$x = \"a\"\nroot = Stack([c, c, bad])\nc = Clicker(\"go\", Action([@Set($x, @Boom())]))\n"
                              "bad = Nope(\"y\")\nt = Query(\"fail\", {}, {})\n");
            auto* c = panelProbe (panel, "c");
            expect (c != nullptr, "clicker built");

            if (c == nullptr)
                return;

            panel.runtime().trigger ("go", {}, c->action);
            panel.flushForTesting();

            juce::StringArray codes;

            for (auto& d : panel.diagnostics())
                codes.add (d.code);

            int lastRuntimeError = -1;

            for (int i = 0; i < codes.size(); ++i)
                if (codes[i] == "runtime-error")
                    lastRuntimeError = i;

            const auto unknown = codes.indexOf ("unknown-component"), tool = codes.indexOf ("tool-error"),
                       action = lastRuntimeError, duplicate = codes.indexOf ("duplicate-reference");
            expect (codes.indexOf ("runtime-error") < unknown, "the evaluator's own runtime-error comes first");
            expect (unknown >= 0 && tool > unknown && action > tool && duplicate > action, "order: " + codes.joinIntoString (","));
        }

        beginTest ("tallRootScrolls (m3-rulings.md Ruling 11)");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 300);
            panelPush (panel, "root = Tall([])\n");
            auto* root = panel.reconciler().find ("root");
            expect (root != nullptr, "root built");

            if (root == nullptr)
                return;

            expect (root->getHeight() == 900, "root is its preferred height: " + juce::String (root->getHeight()));
            auto* viewport = root->getParentComponent() != nullptr ? dynamic_cast<juce::Viewport*> (root->getParentComponent()->getParentComponent()) : nullptr;
            expect (viewport != nullptr && viewport->getViewedComponent() == root, "the root is the viewport's content");
            expect (viewport != nullptr && viewport->getViewHeight() < 900 && viewport->getVerticalScrollBar().isVisible(), "so it scrolls");
            panel.setSize (200, 300);
            expectEquals (root->getHeight(), 900);   // re-measured on resized()
            expect (root->getWidth() <= 200, "and follows the width");
        }

        // Task 12c: a host's footer (Sixteen's empty-slot row) scrolls with the content, after the root, never over it.
        beginTest ("footer sits after the root inside the scrolling content");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 300);
            panelTallHeight = 900;
            juce::Component footer;
            footer.setSize (0, 40);
            footer.setVisible (true);
            panel.setFooter (&footer, 9);
            panelPush (panel, "root = Tall([])\n");
            auto* root = panel.reconciler().find ("root");
            expect (root != nullptr, "root built");

            if (root == nullptr)
                return;

            auto* viewport = dynamic_cast<juce::Viewport*> (panel.getChildComponent (0));   // the Panel's first child
            expect (viewport != nullptr && viewport->getViewedComponent() == root->getParentComponent()
                        && footer.getParentComponent() == root->getParentComponent(), "root and footer share the scrolled content");
            expect (footer.getBounds() == juce::Rectangle<int> (0, 909, root->getWidth(), 40), "under the root, as wide: " + footer.getBounds().toString());
            expect (viewport != nullptr && viewport->getViewedComponent()->getHeight() == 949, "the content ends with the footer");

            footer.setVisible (false);
            panel.setFooter (&footer, 9);
            expect (viewport != nullptr && viewport->getViewedComponent()->getHeight() == 900, "hidden, it takes no space");

            panel.setFooter (nullptr);
            expect (viewport != nullptr && viewport->getViewedComponent() == root && footer.getParentComponent() == nullptr,
                    "removed: the root is the content again");
        }

        beginTest ("rootWidthTracksScrollbar");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (300, 300);
            panelTallHeight = 900;
            panelPush (panel, "root = Tall([])\n");
            auto* root = panel.reconciler().find ("root");
            auto* viewport = root != nullptr && root->getParentComponent() != nullptr
                                 ? dynamic_cast<juce::Viewport*> (root->getParentComponent()->getParentComponent()) : nullptr;
            expect (viewport != nullptr, "viewport found");

            if (viewport != nullptr)
            {
                expect (viewport->getVerticalScrollBar().isVisible(), "the bar is up");
                expectEquals (root->getWidth(), viewport->getMaximumVisibleWidth());
                expect (root->getWidth() < 300, "narrower than the panel: " + juce::String (root->getWidth()));

                panelTallHeight = 100;   // now it fits: the bar goes and the root takes the full width
                panel.setSize (300, 301);
                expect (! viewport->getVerticalScrollBar().isVisible(), "the bar is gone");
                expectEquals (root->getWidth(), viewport->getMaximumVisibleWidth());
                expectEquals (root->getWidth(), 300);
            }

            panelTallHeight = 900;
        }

        beginTest ("notShowingCoalescesThroughTheMessageLoop");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            const auto before = panel.reconciler().passes();

            for (int i = 0; i < 10; ++i)
                panel.push ("root = Stack([])\n" + juce::String (i == 0 ? "" : "\n"));

            expectEquals (panel.reconciler().passes(), before);
            // The first async message can take a while to arrive: wait for the pass, then for any second one.
            for (int waited = 0; waited < 500 && panel.reconciler().passes() == before; waited += 10)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

            juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
            expectEquals (panel.reconciler().passes(), before + 1);
        }

        beginTest ("nestedFlushIsOnePass");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panel.push ("root = Stack([p])\np = Probe(\"x\")\n");
            const auto before = panel.reconciler().passes();
            int hookCalls = 0;
            // Inside the pass: make the panel dirty again (the Runtime reports a change), then flush.
            panelUpdateHook = [&]
            {
                if (++hookCalls == 1)
                {
                    panel.setState ("$z", 1);
                    panel.flushForTesting();
                }
            };
            panel.flushForTesting();
            panelUpdateHook = nullptr;
            expectEquals (hookCalls, 1);
            expectEquals (panel.reconciler().passes(), before + 1);   // the nested flush ran no pass
            panel.flushForTesting();                                  // it left the panel dirty: exactly one more
            expectEquals (panel.reconciler().passes(), before + 2);
            panel.flushForTesting();
            expectEquals (panel.reconciler().passes(), before + 2);
        }

        beginTest ("panelDeletedFromUpdate");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            auto* panel = new render::Panel (registry, {}, tools);
            panel->push ("root = Stack([p])\np = Probe(\"x\")\n");
            panelUpdateHook = [&] { delete panel; panel = nullptr; };
            panel->flushForTesting();
            panelUpdateHook = nullptr;   // after the running update() returned
            expect (panel == nullptr, "deleted from update(), no crash");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        beginTest ("panelDeletedFromLaterUpdateWithFocus");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            PanelShownWindow shown;
            auto* panel = new render::Panel (registry, {}, tools);
            shown.window.addAndMakeVisible (panel);
            panel->setBounds (shown.window.getLocalBounds());
            panelPush (*panel, "root = Stack([p])\np = Probe(\"x\")\n");
            auto* p = panelProbe (*panel, "p");
            expect (p != nullptr, "probe built");

            if (p != nullptr)
            {
                p->grabKeyboardFocus();
                expect (p->hasKeyboardFocus (false), "probe has focus");
            }

            panelUpdateHook = [&] { delete panel; panel = nullptr; };
            panel->applyPatch ("p = Probe(\"y\")\n");   // the same root: an in-place update of the focused child
            panel->flushForTesting();
            panelUpdateHook = nullptr;
            expect (panel == nullptr, "deleted from a later pass's update(), no crash");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        beginTest ("panelDestroyedFromOnEvent");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            auto* panel = new render::Panel (registry, {}, tools);
            panelPush (*panel, "root = Stack([p])\np = Probe(\"x\")\n");
            int events = 0;
            panel->onEvent = [&] (const lang::HostEvent&)
            {
                ++events;
                delete panel;
                panel = nullptr;
            };

            panel->runtime().trigger ("go", {}, juce::var ("go"));
            expectEquals (events, 1);
            expect (panel == nullptr, "the host deleted the panel inside onEvent");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // a pending async update must not touch it
        }

        // Final review I4: the Panel deleted by one control's update(), then an Image and a Modal updated later in the same
        // pass. Their context's services must not point into the deleted Panel (run under ASan to see a dangling read).
        beginTest ("panelDeletedMidPassBeforeImageAndModal");
        {
            render::ComponentRegistry registry;
            render::registerStandardComponents (registry);
            registry.add (panelDef ("Probe", panelProbeSchema, {}, [] { return std::make_unique<PanelProbe>(); }));
            PanelTools tools;
            auto fetches = std::make_shared<std::atomic<int>> (0);
            auto* panel = new render::Panel (registry, {}, tools);
            panel->setImageFetcher ([fetches] (const juce::URL&) { ++*fetches; return std::optional<juce::MemoryBlock>(); });
            panel->push ("root = Stack([p, img, dlg])\np = Probe(\"x\")\nimg = Image(\"A photo\", \"https://a.b/p.png\")\n"
                         "dlg = Modal(\"Title\", true, [m])\nm = TextContent(\"m\")\n");
            panel->end();
            panelUpdateHook = [&] { delete panel; panel = nullptr; };
            panel->flushForTesting();
            panelUpdateHook = nullptr;
            expect (panel == nullptr, "deleted from update(), the later Image and Modal updated without the Panel");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            expectEquals (fetches->load(), 0, "no image asked of the deleted Panel's loader");
        }

        beginTest ("timerTicksQueries");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            panelPush (panel, "root = Stack([p])\np = Probe(\"x\")\nt = Query(\"good\", {}, {n: 0}, 0.1)\n");
            const auto first = tools.calls;
            expect (first >= 1, "the query ran once at the end of the stream");

            formtest::fmWaitFor ([&] { return tools.calls >= first + 2; }, 10000);   // slow runners tick late
            expect (tools.calls >= first + 2, "the 50 ms timer refreshed at least twice after the first run: " + juce::String (tools.calls) + " calls, first run " + juce::String (first));
        }

        // Ledger 119: the Panel's tooltip window answers only for components inside the Panel.
        beginTest ("tooltipsOnlyForThePanelsOwnComponents");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            PanelShownWindow shown;
            juce::TextButton inside ("in"), outside ("out");
            inside.setTooltip ("inside tip");
            outside.setTooltip ("outside tip");
            panel.addAndMakeVisible (inside);
            shown.window.addAndMakeVisible (panel);
            shown.window.addAndMakeVisible (outside);
            juce::TooltipWindow plain;   // JUCE's own lookup, for comparison
            render::PanelTooltips tips (panel);
            expect (! render::PanelTooltips::covers (panel, outside), "the Panel does not cover a component beside it");
            expect (render::PanelTooltips::covers (panel, inside), "the Panel covers its own component");
            expect (tips.getTipFor (outside).isEmpty(), "no tip for a component the Panel does not contain");
            expectEquals (tips.getTipFor (inside), plain.getTipFor (inside), "the Panel's own component gets JUCE's answer");

            if (plain.getTipFor (outside).isEmpty())
                logMessage ("note: JUCE gives no tip here at all (process not in the foreground), so the outside check is vacuous");

            panel.removeChildComponent (&inside);
        }

        beginTest ("rootRebuildKeepsFocus");
        {
            auto registry = panelRegistry();
            PanelTools tools;
            render::Panel panel (registry, {}, tools);
            PanelShownWindow shown;
            shown.window.addAndMakeVisible (panel);
            panel.setBounds (shown.window.getLocalBounds());

            panelPush (panel, "root = Stack([p])\np = Probe(\"x\")\n");
            auto* p = panelProbe (panel, "p");
            expect (p != nullptr, "probe built");

            if (p == nullptr)
                return;

            p->grabKeyboardFocus();
            expect (p->hasKeyboardFocus (false), "probe has focus");

            panel.applyPatch ("root = Row([p])\n");
            panel.flushForTesting();
            expect (panel.reconciler().typeOf ("root") == "Row", "root type changed");
            expect (panelProbe (panel, "p") == p, "the probe is the same object");
            expect (p->hasKeyboardFocus (false), "the same probe has focus again");
        }

        // M5 integration (MOO-952) found a Text in a row Stack left at 0 x 0 after streaming: when a child's preferred size changes but the
        // root's does not, setSize on the root changes nothing, JUCE sends no resized() (juce_Component.cpp setBounds: `if (wasMoved ||
        // wasResized)`), and the Stacks inside keep their stale layout.
        beginTest ("aChildThatGrowsWithoutResizingTheRootIsLaidOutAgain");
        {
            const juce::String head = "root = Stack([a, b], \"row\")\na = TextContent(\"Left\")\nb = TextContent(\"Ri";
            const auto boundsOfB = [] (formtest::FmHarness& h)
            {
                auto* b = h.at ("b");
                return b != nullptr ? b->getBounds() : juce::Rectangle<int>();
            };

            formtest::FmHarness streamed;
            streamed.panel.push (head);
            streamed.panel.flushForTesting();
            const auto early = boundsOfB (streamed);
            streamed.panel.push ("ght\")\n");
            streamed.panel.end();
            streamed.panel.flushForTesting();

            formtest::FmHarness whole;
            whole.load (head + "ght\")\n");
            const auto final = boundsOfB (whole);
            expect (! early.isEmpty() && final.getWidth() > early.getWidth() && final.getHeight() == early.getHeight(),
                    "the text grew wider at the same height: " + early.toString() + " then " + final.toString());
            expectEquals (boundsOfB (streamed).toString(), final.toString(), "streamed in two chunks, b is laid out as in one");

            // The two gallery samples it was found in, streamed one character at a time at 320: the Text sample's third metric
            // ("412") and the Separator sample's "Right" end with a box, the one a single chunk gives them.
            for (const auto& [title, id] : { std::pair<const char*, const char*> { "Text", "plain" }, { "Separator", "right" } })
                for (const auto& sample : gallery::componentSamples())
                    if (sample.title == title)
                    {
                        const auto& program = sample.chunks.front();
                        formtest::FmHarness one, chars;
                        one.panel.setSize (320, 600);
                        chars.panel.setSize (320, 600);
                        one.load (program);

                        for (int i = 0; i < program.length(); ++i)
                        {
                            chars.panel.push (program.substring (i, i + 1));
                            chars.panel.flushForTesting();
                        }

                        chars.panel.end();
                        chars.panel.flushForTesting();
                        auto* a = one.at (id);
                        auto* b = chars.at (id);
                        expect (a != nullptr && b != nullptr && ! a->getBounds().isEmpty(), juce::String (title) + ": " + id + " exists");

                        if (a != nullptr && b != nullptr)
                            expectEquals (b->getBounds().toString(), a->getBounds().toString(),
                                          juce::String (title) + ": " + id + " streamed one character at a time");
                    }
        }

        // Re-review Important 1: JUCE calls resized() only when the size changes, so a stale container that its parent MOVES
        // without resizing must still be laid out again. Row [x, m]: one pass widens x (m moves right) and t inside m (m keeps its
        // size: t stays narrower than `wide`, and m's column does not stretch its children).
        beginTest ("aStaleContainerThatOnlyMovesIsLaidOutAgain");
        {
            const juce::String program = "root = Stack([x, m], \"row\")\nm = Stack([wide, t], \"column\", \"m\", \"start\")\n"
                                         "wide = TextContent(\"A much wider line\")\n";
            const auto bounds = [] (formtest::FmHarness& h, const char* id)
            {
                auto* c = h.at (id);
                return c != nullptr ? c->getBounds() : juce::Rectangle<int>();
            };

            formtest::FmHarness patched;
            patched.load (program + "x = TextContent(\"L\")\nt = TextContent(\"t\")\n");
            const auto mBefore = bounds (patched, "m"), tBefore = bounds (patched, "t");
            patched.patch ("x = TextContent(\"Left, longer\")\nt = TextContent(\"tt tt\")\n");

            formtest::FmHarness whole;
            whole.load (program + "x = TextContent(\"Left, longer\")\nt = TextContent(\"tt tt\")\n");
            const auto mAfter = bounds (whole, "m"), tAfter = bounds (whole, "t");
            expect (mAfter.getX() > mBefore.getX() && mAfter.getWidth() == mBefore.getWidth() && mAfter.getHeight() == mBefore.getHeight(),
                    "m moves and keeps its size: " + mBefore.toString() + " then " + mAfter.toString());
            expect (tAfter.getWidth() > tBefore.getWidth(), "t grows: " + tBefore.toString() + " then " + tAfter.toString());
            expectEquals (bounds (patched, "m").toString(), mAfter.toString(), "m is placed as in one load");
            expectEquals (bounds (patched, "t").toString(), tAfter.toString(), "t, inside the moved m, is laid out again");
        }
    }
};

static PanelTests panelTests;
