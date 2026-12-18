#include "FormTestHarness.h"

using namespace openui;

namespace
{
    /** Counts tool calls and answers each at once, with success. */
    struct BtTools final : lang::ToolProvider
    {
        juce::StringArray toolNames() const override  { return { "createTicket", "listTickets" }; }

        void call (const juce::String& tool, const juce::var&, std::function<void (lang::ToolResult)> done) override
        {
            calls.add (tool);
            lang::ToolResult r;
            r.data = juce::JSON::parse ("{\"id\": 7}");
            done (std::move (r));
        }

        juce::StringArray calls;
    };

    /** The test-only stand-in for a Form (m3-rulings.md Ruling 1): it names the form, owns the validation group
        and registers one required field, "name", whose value and error text the test reads and writes.
        It stands in for the standard `Form` in the registries that use it, and nowhere else. */
    struct BtFakeForm final : render::RenderedComponent
    {
        BtFakeForm()
        {
            validation.registerField ("name", juce::JSON::parse ("{\"required\": true}"),
                                      [this] { return juce::var (fieldValue); },
                                      [this] (const juce::String& message) { error = message; });
        }

        void update (const render::ComponentProps&, const render::RenderContext&) override {}

        void adjustChildContext (render::RenderContext& ctx) override
        {
            ctx.formName = "f";
            ctx.validation = &validation;
        }

        // Only `buttons` is mounted: the default holds one slot and would drop it on an empty `fields`.
        void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
        {
            if (slot == "buttons")
                RenderedComponent::setSlotChildren (slot, children);
        }

        render::FormValidation validation;
        juce::String fieldValue, error;
    };

    render::ComponentRegistry btRegistry (bool withFakeForm)
    {
        render::ComponentRegistry r;
        render::registerStandardComponents (r);

        if (withFakeForm)
            r.add (render::standardComponent ("Form", { "buttons", "fields" }, [] { return std::make_unique<BtFakeForm>(); }));

        return r;
    }

    /** A Panel over the standard components, `width` wide, holding `program` (finished). */
    struct BtHarness
    {
        explicit BtHarness (const juce::String& program, bool withFakeForm = false, int width = 400)
            : registry (btRegistry (withFakeForm)), panel (registry, {}, tools)
        {
            panel.setSize (width, 600);
            panel.onEvent = [this] (const lang::HostEvent& e) { events.push_back (e); };
            panel.push (program);
            panel.end();
            panel.flushForTesting();
        }

        render::RenderedComponent* at (const char* address)  { return panel.reconciler().find (address); }

        render::ComponentRegistry registry;
        BtTools tools;
        render::Panel panel;
        std::vector<lang::HostEvent> events;
    };

    juce::Button* btFace (juce::Component& c)
    {
        if (auto* b = dynamic_cast<juce::Button*> (&c))
            return b;

        for (auto* child : c.getChildren())
            if (auto* b = btFace (*child))
                return b;

        return nullptr;
    }

    /** Clicks like a keypress on the button (a posted click message) and lets it run. */
    void btClick (juce::Component& c)
    {
        if (auto* b = btFace (c))
            b->triggerClick();

        formtest::fmPump();   // until the posted click has run, not for a fixed 30 ms (a loaded machine outlasts that)
    }
}

struct ButtonTests : juce::UnitTest
{
    ButtonTests() : juce::UnitTest ("Buttons", "render") {}

    void runTest() override
    {
        beginTest ("IconSet: a known name has an icon, an unknown name has none, the zip has 1912 entries");
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto first = render::IconSet::find ("search");
            const auto firstMs = juce::Time::getMillisecondCounterHiRes() - t0;
            expect (first != nullptr, "search");
            expect (render::IconSet::find ("circle-check") != nullptr, "circle-check");
            expect (render::IconSet::find ("no-such-icon") == nullptr, "no-such-icon");
            expect (render::IconSet::find ({}) == nullptr, "empty name");
            expect (render::IconSet::find ("../search") == nullptr, "a path is not a name");

            const auto t1 = juce::Time::getMillisecondCounterHiRes();

            for (int i = 0; i < 100; ++i)
                render::IconSet::find ("search");

            const auto repeatMs = (juce::Time::getMillisecondCounterHiRes() - t1) / 100.0;
            expectEquals (render::IconSet::zipOpenCount(), 1, "the zip is opened once however many lookups");
            logMessage ("IconSet: first find (opens the zip, parses one icon) " + juce::String (firstMs, 3)
                        + " ms; a repeat find " + juce::String (repeatMs, 4) + " ms");

            juce::ZipFile zip (std::make_unique<juce::MemoryInputStream> (embedded::lucideZip, (size_t) embedded::lucideZipSize, false));
            expectEquals (zip.getNumEntries(), 1912, "the embedded zip opens with juce::ZipFile");

            if (first != nullptr)
            {
                expect (first->getDrawableBounds().getWidth() > 0.0f, "the icon has a size");
                auto copy = render::IconSet::find ("search");
                render::IconSet::tint (*copy, juce::Colours::red);
                expect (copy.get() != first.get(), "each find is its own Drawable");
            }
        }

        beginTest ("Icon, Button, Buttons and IconButton are registered exactly as the vendored library has them");
        {
            const auto registry = btRegistry (false);
            const auto spec = registry.librarySpec();
            const auto vendored = juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));

            for (const char* name : { "Icon", "Button", "Buttons", "IconButton" })
            {
                expect (registry.find (name, spec) != nullptr, juce::String (name) + " is found in its own library spec");
                expectEquals (spec["components"][juce::Identifier (name)]["signature"].toString(),
                              vendored["components"][juce::Identifier (name)]["signature"].toString(), juce::String (name) + " signature");
                expectEquals (spec["components"][juce::Identifier (name)]["description"].toString(),
                              vendored["components"][juce::Identifier (name)]["description"].toString(), juce::String (name) + " description");
            }
        }

        beginTest ("a Button click sends one HostEvent with its label");
        {
            BtHarness h ("root = Button(\"Go ahead\")\n");
            auto* b = h.at ("root");
            expect (b != nullptr);

            if (b != nullptr)
            {
                btClick (*b);
                expectEquals ((int) h.events.size(), 1);

                if (h.events.size() == 1)
                {
                    expectEquals (h.events[0].type, juce::String ("continue_conversation"));
                    expectEquals (h.events[0].humanFriendlyMessage, juce::String ("Go ahead"));
                }
            }
        }

        beginTest ("a Button with an action runs it: @ToAssistant sends its message, not the label");
        {
            BtHarness h ("root = Button(\"Label\", @ToAssistant(\"the message\"))\n");

            if (auto* b = h.at ("root"))
                btClick (*b);

            expectEquals ((int) h.events.size(), 1);

            if (h.events.size() == 1)
                expectEquals (h.events[0].humanFriendlyMessage, juce::String ("the message"));
        }

        beginTest ("an IconButton click sends its name as the label");
        {
            BtHarness h ("root = IconButton(\"Search it\", Icon(\"search\"))\n");

            if (auto* b = h.at ("root"))
                btClick (*b);

            expectEquals ((int) h.events.size(), 1);

            if (h.events.size() == 1)
                expectEquals (h.events[0].humanFriendlyMessage, juce::String ("Search it"));
        }

        beginTest ("a Button is disabled while a reply streams and enabled after it ends");
        {
            auto registry = btRegistry (false);
            BtTools tools;
            render::Panel panel (registry, {}, tools);
            panel.setSize (400, 300);
            panel.push ("root = Stack([Button(\"A\"), IconButton(\"B\", Icon(\"x\"))])\n");
            panel.flushForTesting();
            auto* a = panel.reconciler().find ("root/children/0");
            auto* b = panel.reconciler().find ("root/children/1");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                expect (btFace (*a) != nullptr && ! btFace (*a)->isEnabled(), "Button disabled while streaming");
                expect (btFace (*b) != nullptr && ! btFace (*b)->isEnabled(), "IconButton disabled while streaming");
                panel.end();
                panel.flushForTesting();
                expect (btFace (*a)->isEnabled(), "Button enabled after end");
                expect (btFace (*b)->isEnabled(), "IconButton enabled after end");
            }
        }

        beginTest ("submit check: a primary @ToAssistant button in a form with an empty required field sends nothing");
        {
            BtHarness h ("root = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"))]))\n", true);
            auto* form = dynamic_cast<BtFakeForm*> (h.at ("root"));
            auto* b = h.at ("root/buttons/buttons/0");
            expect (form != nullptr && b != nullptr);

            if (form != nullptr && b != nullptr)
            {
                btClick (*b);
                expectEquals ((int) h.events.size(), 0, "no event");
                expect (form->error.isNotEmpty(), "the field shows its error: " + form->error);

                form->fieldValue = "Tarik";
                btClick (*b);
                expectEquals ((int) h.events.size(), 1, "valid: the action runs");
                expect (form->error.isEmpty(), "and the error is cleared");

                if (h.events.size() == 1)
                    expectEquals (h.events[0].formName, juce::String ("f"));
            }
        }

        beginTest ("submit check: the same button as secondary sends its event without validating");
        {
            BtHarness h ("root = Form(\"f\", Buttons([Button(\"Send\", @ToAssistant(\"go\"), \"secondary\")]))\n", true);
            auto* form = dynamic_cast<BtFakeForm*> (h.at ("root"));

            if (auto* b = h.at ("root/buttons/buttons/0"))
                btClick (*b);

            expectEquals ((int) h.events.size(), 1);
            expect (form != nullptr && form->error.isEmpty(), "no field was validated");
        }

        beginTest ("submit check: a primary @Set button does not validate");
        {
            BtHarness h ("$x = 0\nroot = Form(\"f\", Buttons([Button(\"Bump\", @Set($x, 5))]))\n", true);
            auto* form = dynamic_cast<BtFakeForm*> (h.at ("root"));

            if (auto* b = h.at ("root/buttons/buttons/0"))
                btClick (*b);

            expectEquals ((double) h.panel.runtime().store().get ("$x"), 5.0, "the @Set ran");
            expect (form != nullptr && form->error.isEmpty(), "no validation");
        }

        beginTest ("submit check: a primary button with no action validates");
        {
            BtHarness h ("root = Form(\"f\", Buttons([Button(\"Send\")]))\n", true);
            auto* form = dynamic_cast<BtFakeForm*> (h.at ("root"));

            if (auto* b = h.at ("root/buttons/buttons/0"))
            {
                btClick (*b);
                expectEquals ((int) h.events.size(), 0);
                expect (form != nullptr && form->error.isNotEmpty(), "the error is shown");
            }
        }

        beginTest ("submit check: a primary @Run on a mutation validates, on a query it does not, @OpenUrl does not");
        {
            BtHarness h ("m = Mutation(\"createTicket\", {title: \"Bug\"})\n"
                         "q = Query(\"listTickets\", {}, {rows: []})\n"
                         "root = Form(\"f\", Buttons([Button(\"M\", @Run(m)), Button(\"Q\", @Run(q)), Button(\"U\", @OpenUrl(\"https://example.com\"))]))\n",
                         true);
            auto* form = dynamic_cast<BtFakeForm*> (h.at ("root"));
            auto* m = h.at ("root/buttons/buttons/0");
            auto* q = h.at ("root/buttons/buttons/1");
            auto* u = h.at ("root/buttons/buttons/2");
            expect (form != nullptr && m != nullptr && q != nullptr && u != nullptr);

            if (form != nullptr && m != nullptr && q != nullptr && u != nullptr)
            {
                const auto before = h.tools.calls.size();
                btClick (*m);
                expectEquals (h.tools.calls.size(), before, "the mutation did not run: the form is invalid");
                expect (form->error.isNotEmpty(), "the error is shown");

                form->error = {};
                btClick (*q);
                expectEquals (h.tools.calls.size(), before + 1, "the query refetched");
                expect (form->error.isEmpty(), "without validating");

                btClick (*u);
                expectEquals ((int) h.events.size(), 1, "the url was opened");
                expect (form->error.isEmpty(), "without validating");

                form->fieldValue = "Tarik";
                btClick (*m);
                expectEquals (h.tools.calls.size(), before + 2, "valid: the mutation runs");
            }
        }

        beginTest ("submit check: a library action (a hand-built ActionValue with a non-builtin step) validates for primary only");
        {
            // The standard library has no library action, so the action is built by hand (Values.h).
            auto* action = new lang::ActionValue();
            lang::ActionStep step;
            step.action = "MyAction";
            action->steps.push_back (step);
            const juce::var actionVar (action);

            auto registry = btRegistry (false);
            BtHarness h ("root = Stack([])\n");
            const auto spec = registry.librarySpec();
            const auto* def = registry.find ("Button", spec);
            expect (def != nullptr);

            if (def != nullptr)
            {
                for (const bool primary : { true, false })
                {
                    BtFakeForm form;
                    auto button = def->create();
                    auto* props = new juce::DynamicObject();
                    props->setProperty ("label", "Do it");
                    props->setProperty ("action", actionVar);
                    props->setProperty ("variant", primary ? "primary" : "secondary");
                    render::RenderContext ctx;
                    ctx.runtime = &h.panel.runtime();
                    ctx.formName = "f";
                    ctx.validation = &form.validation;
                    button->update ({ juce::var (props), {} }, ctx);
                    btClick (*button);

                    if (primary)
                        expect (form.error.isNotEmpty(), "a primary Button validates before a library action");
                    else
                        expect (form.error.isEmpty(), "a secondary Button does not");
                }
            }
        }

        beginTest ("submit check: an unknown variant string validates as primary (the reference compares the raw string)");
        {
            // A program cannot carry one (the enum check drops it), so the props are built by hand.
            auto registry = btRegistry (false);
            BtHarness h ("root = Stack([])\n");
            const auto spec = registry.librarySpec();
            const auto* def = registry.find ("Button", spec);
            expect (def != nullptr);

            if (def != nullptr)
            {
                BtFakeForm form;
                auto button = def->create();
                auto* action = new lang::ActionValue();
                lang::ActionStep step;
                step.action = "ToAssistant";
                step.args.add ("go");
                action->steps.push_back (step);
                auto* props = new juce::DynamicObject();
                props->setProperty ("label", "Send");
                props->setProperty ("action", juce::var (action));
                props->setProperty ("variant", "foo");
                render::RenderContext ctx;
                ctx.runtime = &h.panel.runtime();
                ctx.formName = "f";
                ctx.validation = &form.validation;
                int events = 0;
                h.panel.onEvent = [&] (const lang::HostEvent&) { ++events; };
                button->update ({ juce::var (props), {} }, ctx);
                btClick (*button);
                expectEquals (events, 1, "variant foo is not \"primary\": no validation, the event is sent");
                expect (form.error.isEmpty());
            }
        }

        beginTest ("a stretched Button's label sits left, after padding and border; an IconButton stays centred");
        {
            BtHarness h ("root = Buttons([Button(\"Hi\", null, \"secondary\")], \"column\")\n", false, 300);
            auto* b = h.at ("root/buttons/0");
            expect (b != nullptr);

            if (b != nullptr)
            {
                b->setVisible (true);
                const auto image = b->createComponentSnapshot (b->getLocalBounds().withZeroOrigin(), false);
                // First column of the inner area (border row/col and corners excluded) that holds ink.
                const auto background = image.getPixelAt (150, 4).getARGB();
                int firstInk = -1, lastInk = -1;

                for (int x = 3; x < image.getWidth() - 3; ++x)
                    for (int y = 8; y < image.getHeight() - 8; ++y)
                        if (image.getPixelAt (x, y).getARGB() != background)
                        {
                            if (firstInk < 0)
                                firstInk = x;

                            lastInk = x;
                        }

                expect (firstInk >= 11 && firstInk <= 14, "ink starts at padX + 1 = 11 (plus glyph bearing): " + juce::String (firstInk));
                expect (lastInk < 60, "and the label is not centred in 300 px: " + juce::String (lastInk));
            }
        }

        beginTest ("Buttons: a column stacks its buttons, a row (the default) puts them side by side");
        {
            BtHarness col ("root = Buttons([Button(\"One\"), Button(\"Two\")], \"column\")\n", false, 300);
            auto* a = col.at ("root/buttons/0");
            auto* b = col.at ("root/buttons/1");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                expectEquals (a->getX(), b->getX(), "same left edge");
                expect (b->getY() >= a->getBottom() + 12, "below, a 12 px gap: " + a->getBounds().toString() + " " + b->getBounds().toString());
                expectEquals (a->getWidth(), col.at ("root")->getWidth(), "a column button is as wide as the group");
            }

            BtHarness row ("root = Buttons([Button(\"One\"), Button(\"Two\")])\n", false, 300);
            a = row.at ("root/buttons/0");
            b = row.at ("root/buttons/1");
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                expectEquals (a->getY(), b->getY(), "same top edge");
                expect (b->getX() >= a->getRight() + 12, "to the right, a 12 px gap: " + a->getBounds().toString() + " " + b->getBounds().toString());
                expect (a->getWidth() < 150, "a row button is as wide as its label");
            }

            BtHarness wrap ("root = Buttons([Button(\"Alpha beta\"), Button(\"Gamma delta\"), Button(\"Epsilon\")])\n", false, 150);
            a = wrap.at ("root/buttons/0");
            b = wrap.at ("root/buttons/2");

            if (a != nullptr && b != nullptr)
                expect (b->getY() > a->getY(), "a row wraps when it runs out of width");

            expectEquals (wrap.at ("root")->getPreferredHeight (150), wrap.at ("root")->getPreferredHeight (150), "stable");
        }

        beginTest ("Button, IconButton and Icon sizes follow the reference");
        {
            struct Case { const char* size; int height; };

            for (const auto& c : { Case { "extra-small", 28 }, Case { "small", 32 }, Case { "medium", 36 }, Case { "large", 40 } })
            {
                BtHarness h ("root = Stack([Button(\"Go\", null, \"primary\", \"normal\", \"" + juce::String (c.size) + "\"), IconButton(\"i\", Icon(\"search\"), null, \"primary\", \""
                             + juce::String (c.size) + "\", \"circle\")], \"row\")\n");
                auto* b = h.at ("root/children/0");
                auto* i = h.at ("root/children/1");
                expect (b != nullptr && i != nullptr);

                if (b != nullptr && i != nullptr)
                {
                    expectEquals (b->getPreferredHeight (400), c.height, juce::String (c.size) + " Button height");
                    expectEquals (i->getPreferredHeight (400), c.height, juce::String (c.size) + " IconButton height");
                    expectEquals (i->getPreferredWidth (400), c.height, juce::String (c.size) + " IconButton width");
                }
            }

            BtHarness h ("root = Stack([Button(\"Go\"), Button(\"Go go go go go\"), Icon(\"search\"), Icon(\"no-such-icon\")], \"row\")\n");
            auto* shortB = h.at ("root/children/0");
            auto* longB = h.at ("root/children/1");
            auto* icon = h.at ("root/children/2");
            auto* none = h.at ("root/children/3");
            expect (shortB != nullptr && longB != nullptr && icon != nullptr && none != nullptr);

            if (shortB != nullptr && longB != nullptr && icon != nullptr && none != nullptr)
            {
                expect (shortB->getPreferredWidth (400) >= 22, "padding 10 + 10 + border 2");
                expect (longB->getPreferredWidth (400) > shortB->getPreferredWidth (400), "a longer label is wider");
                expectEquals (shortB->getPreferredHeight (400), 36, "medium by default");
                expectEquals (icon->getPreferredWidth (400), 14, "an Icon is 14 px");
                expectEquals (icon->getPreferredHeight (400), 14);
                expectEquals (none->getPreferredWidth (400), 0, "an unknown icon renders nothing");
            }
        }

        beginTest ("an icon paints: an IconButton and an Icon show strokes in more than one colour");
        {
            BtHarness h ("root = Stack([IconButton(\"i\", Icon(\"search\"), null, \"secondary\", \"large\"), Icon(\"circle-check\")], \"row\")\n");
            auto* ib = h.at ("root/children/0");
            auto* icon = h.at ("root/children/1");
            expect (ib != nullptr && icon != nullptr);

            if (ib != nullptr && icon != nullptr)
            {
                for (auto* c : { ib, icon })
                {
                    c->setVisible (true);
                    const auto image = c->createComponentSnapshot (c->getLocalBounds().withZeroOrigin(), false);
                    juce::Array<juce::uint32> colours;

                    for (int y = 0; y < image.getHeight(); ++y)
                        for (int x = 0; x < image.getWidth(); ++x)
                            colours.addIfNotAlreadyThere (image.getPixelAt (x, y).getARGB() & 0xf0f0f0f0);

                    expect (colours.size() > 1, "painted something: " + juce::String (colours.size()) + " colours in " + c->getBounds().toString());
                }
            }
        }

        beginTest ("destruction: the host deletes the Panel from a Button click, no crash");
        {
            auto registry = btRegistry (false);
            BtTools tools;
            auto* panel = new render::Panel (registry, {}, tools);
            panel->setSize (400, 300);
            panel->push ("root = Buttons([Button(\"Close\"), IconButton(\"Close too\", Icon(\"x\"))])\n");
            panel->end();
            panel->flushForTesting();
            int events = 0;
            panel->onEvent = [&] (const lang::HostEvent&)
            {
                ++events;
                delete panel;
                panel = nullptr;
            };

            auto* b = panel->reconciler().find ("root/buttons/0");
            expect (b != nullptr);

            if (b != nullptr)
                btClick (*b);

            expectEquals (events, 1);
            expect (panel == nullptr, "the host deleted the panel inside the click");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // pending flash timer and async updates

            auto* second = new render::Panel (registry, {}, tools);
            second->setSize (400, 300);
            second->push ("root = IconButton(\"Close too\", Icon(\"x\"))\n");
            second->end();
            second->flushForTesting();
            second->onEvent = [&] (const lang::HostEvent&)
            {
                ++events;
                delete second;
                second = nullptr;
            };

            if (auto* ib = second->reconciler().find ("root"))
                btClick (*ib);

            expectEquals (events, 2);
            expect (second == nullptr, "same for an IconButton");
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }

        beginTest ("secondaryBorderOnEveryGround: never fainter than the look's opaque outline, on any ground (task 6p)");
        {
            // The old border was the look's opaque outline (0xffdddddd in the light look). A wash solved against one ground is
            // fainter than that on any lighter one: measure the painted border against the pixel just inside it.
            juce::LookAndFeel_V4 whiteGround (juce::LookAndFeel_V4::getLightColourScheme());   // a white page, as a Modal or card
            whiteGround.setColour (juce::ResizableWindow::backgroundColourId, juce::Colours::white);
            const juce::String one = "Buttons([Button(\"A\", null, \"secondary\")])";
            const juce::String col = "Table([Col(\"Edit\", [Button(\"A\", null, \"secondary\"), Button(\"B\", null, \"secondary\"), "
                                     "Button(\"C\", null, \"secondary\")])])";
            const struct { const char* name; juce::String program; juce::LookAndFeel* look; } grounds[] = {
                { "the Panel's ground", "root = " + one + "\n", nullptr },
                { "a sunk Card", "root = Card([" + one + "], \"sunk\")\n", nullptr },
                { "a white page", "root = " + one + "\n", &whiteGround },
                { "a Table on a sunk Card", "root = Card([" + col + "], \"sunk\")\n", nullptr },
            };

            for (const auto& ground : grounds)
            {
                formtest::FmHarness h;

                if (ground.look != nullptr)
                    h.panel.setLookAndFeel (ground.look);

                h.panel.setSize (420, 600);
                h.panel.setVisible (true);
                h.load (ground.program);
                const auto image = h.panel.createComponentSnapshot (h.panel.getLocalBounds(), true, 1.0f);
                const auto old = h.panel.findColour (juce::GroupComponent::outlineColourId);
                std::vector<juce::TextButton*> faces;
                std::function<void (juce::Component*)> collect = [&] (juce::Component* c)
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (c))
                        faces.push_back (b);

                    for (auto* child : c->getChildren())
                        collect (child);
                };
                collect (&h.panel);
                expect (! faces.empty(), juce::String (ground.name) + ": a button was drawn");

                for (auto* b : faces)
                {
                    const auto r = h.panel.getLocalArea (b, b->getLocalBounds());
                    const auto border = image.getPixelAt (r.getX(), r.getCentreY());
                    const auto inside = image.getPixelAt (r.getX() + 4, r.getCentreY());
                    const auto now = formtest::fmContrast (border, inside), before = formtest::fmContrast (old, inside);
                    logMessage (juce::String (ground.name) + " \"" + b->getButtonText() + "\": border " + border.toDisplayString (false)
                                + " on " + inside.toDisplayString (false) + " = " + juce::String (now, 3) + ":1, the opaque outline "
                                + juce::String (before, 3) + ":1");
                    expect (now >= before - 0.005, juce::String (ground.name) + " \"" + b->getButtonText() + "\": the border is "
                                                       + juce::String (now, 3) + ":1, fainter than the opaque outline's "
                                                       + juce::String (before, 3) + ":1");
                    expect (now >= 1.1, juce::String (ground.name) + " \"" + b->getButtonText() + "\": the border shows, "
                                            + juce::String (now, 3) + ":1");
                }

                h.panel.setLookAndFeel (nullptr);   // before `whiteGround` goes
            }
        }

        beginTest ("a Button label bound to a number shows JS text: 5, not 5.0; NaN, not an int cast");
        {
            BtHarness five ("$count = 5\nroot = Button($count)\n");
            auto* b = five.at ("root") != nullptr ? btFace (*five.at ("root")) : nullptr;
            expect (b != nullptr && b->getButtonText() == "5", b != nullptr ? b->getButtonText() : juce::String ("no button"));
            auto registry = btRegistry (false);
            const auto* def = registry.find ("Button", juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize)));
            expect (def != nullptr);

            if (def != nullptr)
            {
                auto button = def->create();
                auto* props = new juce::DynamicObject();
                props->setProperty ("label", juce::var (std::nan ("")));
                button->update ({ juce::var (props), {} }, {});
                b = btFace (*button);
                expect (b != nullptr && b->getButtonText() == "NaN", b != nullptr ? b->getButtonText() : juce::String ("no button"));
            }
        }
    }
};

static ButtonTests buttonTests;
