#include <openui_juce/openui_juce.h>

using namespace openui;

namespace
{
    juce::var json (const char* text)  { return juce::JSON::parse (juce::String::fromUTF8 (text)); }

    // As the standard Stack (vendored library.json): `children` items are `{}`, so a nested list is kept.
    const char* stackSchema = R"({"type":"object","properties":{"children":{"type":"array","items":{}}},"required":["children"]})";
    const char* clickerSchema = R"({"type":"object","properties":{"label":{"type":"string"},"action":{"$ref":"#/$defs/ActionExpression"}},"required":["label"]})";
    const char* probeSchema = R"({"type":"object","properties":{"label":{"type":"string"},"value":{"type":"string"}},"required":["label"]})";
    const char* boxSchema = R"({"type":"object","properties":{"title":{"type":"string"},"body":{"type":"array","items":{"anyOf":[{"$ref":"#/$defs/Probe"}]}}},"required":["title"]})";

    int probesAlive = 0;

    /** Records what it was told; wants focus, so the focus tests can give it the caret. */
    struct ReconcilerProbe : render::RenderedComponent
    {
        ReconcilerProbe()   { ++probesAlive; setWantsKeyboardFocus (true); setSize (100, 20); }
        ~ReconcilerProbe() override  { --probesAlive; }

        void update (const render::ComponentProps& p, const render::RenderContext&) override
        {
            label = p.props["label"].toString();
            value = p.props["value"];
            action = p.props["action"];
            bindings = p.bindings;
        }

        juce::String label;
        juce::var value, action;
        std::map<juce::String, juce::String> bindings;
    };

    struct ReconcilerStack : render::RenderedComponent
    {
        ReconcilerStack()  { setSize (300, 200); }
        void update (const render::ComponentProps&, const render::RenderContext&) override {}
    };

    render::ComponentDef reconcilerDef (const char* name, const char* schema, juce::StringArray slots,
                                        std::function<std::unique_ptr<render::RenderedComponent>()> create)
    {
        render::ComponentDef def { name, json (schema), name, std::move (slots), std::move (create) };
        def.bindable = { "value" };
        return def;
    }

    render::ComponentRegistry makeRegistry (bool withBox)
    {
        render::ComponentRegistry r;
        r.add (reconcilerDef ("Stack", stackSchema, { "children" }, [] { return std::make_unique<ReconcilerStack>(); }));
        r.add (reconcilerDef ("Probe", probeSchema, {}, [] { return std::make_unique<ReconcilerProbe>(); }));
        r.add (reconcilerDef ("Clicker", clickerSchema, {}, [] { return std::make_unique<ReconcilerProbe>(); }));
        r.add (reconcilerDef ("Probe2", probeSchema, {}, [] { return std::make_unique<ReconcilerProbe>(); }));

        if (withBox)
            r.add (reconcilerDef ("Box", boxSchema, { "body" }, [] { return std::make_unique<ReconcilerStack>(); }));

        return r;
    }

    struct NoTools : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }
        void call (const juce::String&, const juce::var&, std::function<void (lang::ToolResult)> done) override  { done ({}); }
    };

    /** A Runtime and a Reconciler over the test library. `rendering` is the registry the reconciler
        uses; the library always holds every component (Box included). */
    struct Harness
    {
        explicit Harness (bool renderBox = true)
            : full (makeRegistry (true)), rendering (makeRegistry (renderBox)), spec (full.librarySpec ("Stack")),
              runtime (*lang::Library::fromJson (spec), {}, tools), reconciler (rendering, spec) {}

        render::RenderedComponent* load (const char* program)
        {
            runtime.push (program);
            runtime.end();
            return pass();
        }

        render::RenderedComponent* patch (const char* text)
        {
            runtime.applyPatch (text);
            return pass();
        }

        render::RenderedComponent* pass()
        {
            render::RenderContext ctx;
            ctx.runtime = &runtime;
            return reconciler.reconcile (runtime.current(), runtime.store(), ctx);
        }

        ReconcilerProbe* probe (const char* address) const  { return dynamic_cast<ReconcilerProbe*> (reconciler.find (address)); }

        NoTools tools;
        render::ComponentRegistry full, rendering;
        juce::var spec;
        lang::Runtime runtime;
        render::Reconciler reconciler;
    };

    /** A real window on the desktop: focus needs isShowing() and a peer. */
    struct ShownWindow
    {
        ShownWindow()
        {
            window.setBounds (100, 100, 300, 300);
            window.addToDesktop (juce::ComponentPeer::windowHasTitleBar);
            window.setVisible (true);
            window.toFront (true);
        }

        ~ShownWindow()
        {
            window.removeAllChildren();
            window.removeFromDesktop();
        }

        void show (juce::Component* root)
        {
            if (root != nullptr && root->getParentComponent() != &window)
            {
                window.addAndMakeVisible (root);
                root->setBounds (window.getLocalBounds());
            }
        }

        juce::Component window;
    };
}

struct ReconcilerTests : juce::UnitTest
{
    ReconcilerTests() : juce::UnitTest ("Reconciler", "render") {}

    void runTest() override
    {
        identityTests();
        lifecycleTests();
        dataTests();
        focusTests();
    }

private:
    void identityTests()
    {
        beginTest ("inlineSiblingsKeepIdentity");
        {
            Harness h;
            auto* root = h.load ("root = Stack([Probe(\"a\"), Probe(\"b\")])\n");
            auto* a = h.probe ("root/children/0");
            auto* b = h.probe ("root/children/1");
            expect (root != nullptr && a != nullptr && b != nullptr, "built");
            expectEquals (h.reconciler.builds(), 3);
            expectEquals (h.reconciler.updates(), 0);
            expectEquals (h.reconciler.addresses().joinIntoString (","), juce::String ("root,root/children/0,root/children/1"));

            expect (h.pass() == root, "same root");
            expect (h.probe ("root/children/0") == a && h.probe ("root/children/1") == b, "same pointers");
            expectEquals (h.reconciler.builds(), 3);
            expectEquals (h.reconciler.updates(), 0);
            expect (a != nullptr && a->getParentComponent() == root, "mounted in the Stack");
            expectEquals (a != nullptr ? a->label : juce::String(), juce::String ("a"));
        }

        beginTest ("forwardRefDoesNotShiftInline");
        {
            Harness h;
            h.runtime.push ("root = Stack([h, Probe(\"a\")])\n");
            h.pass();
            auto* a = h.probe ("root/children/1");
            expect (a != nullptr, "the inline Probe sits at its source index before h exists");
            expect (h.reconciler.find ("h") == nullptr);

            h.runtime.push ("h = Probe(\"h\")\n");
            h.runtime.end();
            h.pass();
            auto* hc = h.reconciler.find ("h");
            expect (h.probe ("root/children/1") == a, "same pointer after h arrives");
            expect (hc != nullptr, "h built");
            expect (hc != nullptr && a != nullptr && hc->getY() < a->getY(), "h laid out first");
        }

        beginTest ("nestedListKeepsIdentityWhileForwardRefPending (m3-rulings.md Ruling 9)");
        {
            Harness h;
            h.runtime.push ("root = Stack([header, rows])\nrows = [Probe(\"a\"), Probe(\"b\")]\n");
            h.pass();
            auto* a = h.probe ("root/children/1/0");
            auto* b = h.probe ("root/children/1/1");
            expect (a != nullptr && b != nullptr, "rows at their written index 1 before header exists");

            h.runtime.push ("header = Probe(\"h\")\n");
            h.runtime.end();
            h.pass();
            expect (h.probe ("root/children/1/0") == a && h.probe ("root/children/1/1") == b, "same pointers after header arrives");
            expect (h.reconciler.find ("header") != nullptr, "header built");
        }

        beginTest ("eachInListKeepsIdentityWhileForwardRefPending (m3-rulings.md Ruling 9)");
        {
            Harness h;
            h.runtime.push ("$items = [\"a\", \"b\"]\nroot = Stack([header, @Each($items, \"i\", Probe(i))])\n");
            h.pass();
            auto* a = h.probe ("root/children/1/0");
            auto* b = h.probe ("root/children/1/1");
            expect (a != nullptr && b != nullptr, "items at written index 1 before header exists");

            h.runtime.push ("header = Probe(\"h\")\n");
            h.runtime.end();
            h.pass();
            expect (h.probe ("root/children/1/0") == a && h.probe ("root/children/1/1") == b, "same pointers after header arrives");
        }

        beginTest ("unnamedSiblingCollisionRendersBoth");
        {
            Harness h;
            auto* root = h.load ("a = [Probe(\"p\"), Probe(\"q\")]\nroot = Stack(@Each([0, 0], \"x\", a[x]))\n");
            expect (root != nullptr && root->getNumChildComponents() == 2, "both render");
            expect (h.reconciler.diagnostics().empty(), "no duplicate-reference for unnamed components");
            const auto before = h.reconciler.builds();
            h.pass();
            expectEquals (h.reconciler.builds(), before, "stable across passes");
        }

        beginTest ("namedStatementMovesParent");
        {
            Harness h;
            h.load ("root = Stack([a, b])\na = Stack([p])\nb = Stack([])\np = Probe(\"p\")\n");
            auto* p = h.probe ("p");
            expect (p != nullptr && p->getParentComponent() == h.reconciler.find ("a"), "under a");

            h.patch ("a = Stack([])\nb = Stack([p])\n");
            expect (h.probe ("p") == p, "same pointer");
            expect (p->getParentComponent() == h.reconciler.find ("b"), "now under b");
        }

        beginTest ("duplicateReferenceRendersOnce");
        {
            Harness h;
            auto* root = h.load ("root = Stack([p, p])\np = Probe(\"p\")\n");
            expectEquals (h.reconciler.builds(), 2);
            expect (root != nullptr && root->getNumChildComponents() == 1, "one control");
            expectEquals ((int) h.reconciler.diagnostics().size(), 1);

            if (! h.reconciler.diagnostics().empty())
            {
                const auto& d = h.reconciler.diagnostics().front();
                expectEquals (d.source, juce::String ("renderer"));
                expectEquals (d.statementId, juce::String ("p"));
                expect (d.warning, "a warning");
            }

            h.pass();
            expectEquals ((int) h.reconciler.diagnostics().size(), 1, "per pass, not accumulated");
        }
    }

    void lifecycleTests()
    {
        beginTest ("typeChangeRebuilds");
        {
            Harness h;
            const int before = probesAlive;
            h.load ("root = Stack([p])\np = Probe(\"p\")\n");
            auto* old = h.probe ("p");
            expectEquals (probesAlive, before + 1);

            h.patch ("p = Probe2(\"p\")\n");
            auto* now = h.probe ("p");
            expect (now != nullptr && now != old, "a new control");
            expectEquals (probesAlive, before + 1, "the old one was destroyed");
            expect (now != nullptr && now->getParentComponent() == h.reconciler.find ("root"), "mounted");
        }

        beginTest ("removedStatementDestroyed");
        {
            Harness h;
            const int before = probesAlive;
            auto* root = h.load ("root = Stack([p, q])\np = Probe(\"p\")\nq = Probe(\"q\")\n");
            expect (h.reconciler.addresses().contains ("p"));

            h.patch ("root = Stack([q])\n");
            expect (! h.reconciler.addresses().contains ("p"), "p gone");
            expect (h.reconciler.addresses().contains ("q"), "q kept");
            expectEquals (probesAlive, before + 1);
            expectEquals (root->getNumChildComponents(), 1);
        }

        beginTest ("eachGrowsAndShrinks");
        {
            Harness h;
            h.load ("$items = [\"a\", \"b\"]\nroot = Stack(@Each($items, \"i\", Probe(i)))\n");
            auto* first = h.probe ("root/children/0");
            auto* second = h.probe ("root/children/1");
            expect (first != nullptr && second != nullptr, "two items");

            h.runtime.setState ("$items", juce::Array<juce::var> { "a", "b", "c" });
            h.pass();
            expect (h.probe ("root/children/0") == first && h.probe ("root/children/1") == second, "kept by index");
            expect (h.probe ("root/children/2") != nullptr, "third built");

            h.runtime.setState ("$items", juce::Array<juce::var> { "z" });
            auto* root = h.pass();
            expect (h.probe ("root/children/0") == first, "index 0 kept");
            expectEquals (first->label, juce::String ("z"));
            expect (h.reconciler.find ("root/children/1") == nullptr && h.reconciler.find ("root/children/2") == nullptr, "shrunk");
            expectEquals (root->getNumChildComponents(), 1);
        }
    }

    void dataTests()
    {
        beginTest ("boundPropFollowsStore");
        {
            Harness h;
            h.load ("$v = \"one\"\nroot = Stack([Probe(\"x\", $v)])\n");
            auto* p = h.probe ("root/children/0");
            expect (p != nullptr);
            expectEquals (p->value.toString(), juce::String ("one"));
            expectEquals (p->bindings["value"], juce::String ("$v"));

            const int updatesBefore = h.reconciler.updates();
            h.runtime.setState ("$v", "two");
            h.pass();
            expectEquals (h.reconciler.updates() - updatesBefore, 1);
            expectEquals (p->value.toString(), juce::String ("two"));

            h.pass();
            expectEquals (h.reconciler.updates() - updatesBefore, 1, "no change: no update");
        }

        beginTest ("actionExpressionChangeUpdates");
        {
            Harness h;
            h.load ("$n = 1\nroot = Stack([Clicker(\"go\", @Set($n, $n + 1))])\n");
            auto* c = h.probe ("root/children/0");
            expect (c != nullptr && lang::asAction (c->action) != nullptr, "an action prop");

            const int before = h.reconciler.updates();
            h.patch ("root = Stack([Clicker(\"go\", @Set($n, $n * 2))])\n");   // same value now: both give 2
            expect (h.probe ("root/children/0") == c, "same control");
            expectEquals (h.reconciler.updates() - before, 1, "a new expression is an update");

            h.runtime.setState ("$n", 3);
            h.runtime.trigger ("go", {}, c->action);
            expectEquals ((int) h.runtime.store().get ("$n"), 6, "the control runs the new expression");
        }

        beginTest ("unknownToRegistryFallsBack");
        {
            Harness h (false);
            auto* root = h.load ("root = Stack([Box(\"t\", [Probe(\"a\"), Probe(\"b\")])])\n");
            auto* box = h.reconciler.find ("root/children/0");
            auto* a = h.probe ("root/children/0/body/0");
            auto* b = h.probe ("root/children/0/body/1");
            expect (box != nullptr && box->getParentComponent() == root, "the fallback is mounted");
            expect (a != nullptr && b != nullptr, "its children are built");
            expect (a->getParentComponent() == box && b->getParentComponent() == box, "a column of the children");
            expect (b->getY() > a->getY(), "stacked");
            expectEquals (h.reconciler.typeOf ("root/children/0"), juce::String ("(fallback)Box"));
            expectEquals (h.reconciler.typeOf ("root"), juce::String ("Stack"));
        }
    }

    void focusTests()
    {
        beginTest ("removingFocusedControl");
        {
            Harness h;
            ShownWindow shown;
            shown.show (h.load ("root = Stack([p, q])\np = Probe(\"p\")\nq = Probe(\"q\")\n"));
            auto* p = h.probe ("p");
            p->grabKeyboardFocus();
            expect (p->hasKeyboardFocus (false), "p has focus");

            shown.show (h.patch ("root = Stack([q])\n"));
            expect (! h.reconciler.addresses().contains ("p"), "p gone");
            auto* focused = juce::Component::getCurrentlyFocusedComponent();
            expect (focused == nullptr || focused == h.reconciler.find ("root") || focused == h.reconciler.find ("q")
                        || focused == &shown.window, "focus left cleanly to a live component");
        }

        beginTest ("reparentKeepsFocus");
        {
            Harness h;
            ShownWindow shown;
            shown.show (h.load ("root = Stack([a, b])\na = Stack([p])\nb = Stack([])\np = Probe(\"p\")\n"));
            auto* p = h.probe ("p");
            p->grabKeyboardFocus();
            expect (p->hasKeyboardFocus (false), "p has focus");

            shown.show (h.patch ("a = Stack([])\nb = Stack([p])\n"));
            expect (h.probe ("p") == p && p->getParentComponent() == h.reconciler.find ("b"), "moved");
            expect (p->hasKeyboardFocus (false), "p still has focus after the move");
        }
    }
};

static ReconcilerTests reconcilerTests;
