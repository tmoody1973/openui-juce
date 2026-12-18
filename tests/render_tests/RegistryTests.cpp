#include <openui_juce/openui_juce.h>

using namespace openui;

namespace
{
    juce::var schemaOf (const char* json)  { return juce::JSON::parse (juce::String::fromUTF8 (json)); }

    const char* probeSchema = R"({"type":"object","properties":{"label":{"type":"string"}},"required":["label"]})";

    struct ProbeComponent : render::RenderedComponent
    {
        void update (const render::ComponentProps&, const render::RenderContext&) override {}
    };

    render::ComponentDef probeDef (const char* schema = probeSchema)
    {
        render::ComponentDef def;
        def.name = "Probe";
        def.propsSchema = schemaOf (schema);
        def.description = "A probe";
        def.create = [] { return std::make_unique<ProbeComponent>(); };
        return def;
    }

    juce::var embeddedStandardLibrary()
    {
        return juce::JSON::parse (juce::String::fromUTF8 (embedded::standardLibraryJson, embedded::standardLibraryJsonSize));
    }
}

struct RegistryTests : juce::UnitTest
{
    RegistryTests() : juce::UnitTest ("Registry", "render") {}

    void runTest() override
    {
        beginTest ("a registered component is a valid LibrarySpec entry");
        {
            render::ComponentRegistry registry;
            registry.add (probeDef());
            // The root must name a registered component (prompt.md 2.2), so ask for Probe, not the default Stack.
            const auto spec = registry.librarySpec ("Probe");
            const auto library = lang::Library::fromJson (spec);
            expect (library.has_value(), "Library::fromJson accepts the assembled spec");

            const auto* probe = library ? library->findComponent ("Probe") : nullptr;
            expect (probe != nullptr, "Probe is found");

            if (probe != nullptr)
            {
                expectEquals ((int) probe->props.size(), 1);
                expect (probe->props[0].required, "label is required");
            }

            expectEquals (spec["components"]["Probe"]["signature"].toString(), juce::String ("Probe(label: string)"));
            expectEquals (spec["components"]["Probe"]["description"].toString(), juce::String ("A probe"));
            expectEquals (spec["root"].toString(), juce::String ("Probe"));
            expectEquals (registry.librarySpec()["root"].toString(), juce::String ("Stack"));
            expect (! lang::Library::fromJson (registry.librarySpec()).has_value(), "a root nobody registered is refused");
        }

        beginTest ("find returns the definition only when the spec's schema is JSON-equal");
        {
            render::ComponentRegistry registry;
            registry.add (probeDef());
            const auto spec = registry.librarySpec();
            expect (registry.find ("Probe", spec) != nullptr, "equal schema finds it");
            expect (registry.find ("Missing", spec) == nullptr, "unknown name is null");

            render::ComponentRegistry other;
            other.add (probeDef (R"({"type":"object","properties":{"label":{"type":"string"},"extra":{"type":"number"}},"required":["label"]})"));
            expect (registry.find ("Probe", other.librarySpec()) == nullptr, "a different schema is null");

        }

        beginTest ("find ignores key order except the order of the top-level properties");
        {
            const char* rulesSchema = R"({"type":"object","properties":{"name":{"type":"string"},"rules":{"type":"object","properties":{"required":{"type":"boolean"},"min":{"type":"number","minimum":1}},"additionalProperties":false}},"required":["name"],"additionalProperties":false})";
            render::ComponentRegistry registry;
            registry.add (probeDef (rulesSchema));
            const auto specFor = [] (const char* schema)
            {
                render::ComponentRegistry other;
                other.add (probeDef (schema));
                return other.librarySpec();
            };

            // (a) the argument positions swapped: a different component.
            expect (registry.find ("Probe", specFor (R"({"type":"object","properties":{"rules":{"type":"object","properties":{"required":{"type":"boolean"},"min":{"type":"number","minimum":1}},"additionalProperties":false},"name":{"type":"string"}},"required":["name"],"additionalProperties":false})")) == nullptr,
                    "reordered properties");

            // (b) only the top-level keys moved.
            expect (registry.find ("Probe", specFor (R"({"additionalProperties":false,"required":["name"],"properties":{"name":{"type":"string"},"rules":{"type":"object","properties":{"required":{"type":"boolean"},"min":{"type":"number","minimum":1}},"additionalProperties":false}},"type":"object"})")) != nullptr,
                    "reordered top-level keys");

            // (c) keys moved inside a nested sub-schema, including its own `properties`.
            expect (registry.find ("Probe", specFor (R"({"type":"object","properties":{"name":{"type":"string"},"rules":{"additionalProperties":false,"properties":{"min":{"minimum":1,"type":"number"},"required":{"type":"boolean"}},"type":"object"}},"required":["name"],"additionalProperties":false})")) != nullptr,
                    "reordered nested keys");

            // (d) 1 and 1.0 are the same number.
            expect (registry.find ("Probe", specFor (R"({"type":"object","properties":{"name":{"type":"string"},"rules":{"type":"object","properties":{"required":{"type":"boolean"},"min":{"type":"number","minimum":1.0}},"additionalProperties":false}},"required":["name"],"additionalProperties":false})")) != nullptr,
                    "1 equals 1.0");

            // A changed value still differs.
            expect (registry.find ("Probe", specFor (R"({"type":"object","properties":{"name":{"type":"string"},"rules":{"type":"object","properties":{"required":{"type":"boolean"},"min":{"type":"number","minimum":2}},"additionalProperties":false}},"required":["name"],"additionalProperties":false})")) == nullptr,
                    "a different value");
        }

        beginTest ("ComponentDef keeps the aggregate order name, propsSchema, description, slots, create");
        {
            render::ComponentDef def { "Stack", schemaOf (probeSchema), "desc", juce::StringArray { "children" },
                                       [] { return std::make_unique<ProbeComponent>(); } };
            expectEquals (def.name, juce::String ("Stack"));
            expectEquals (def.slots.joinIntoString (","), juce::String ("children"));
            expect (def.create != nullptr && def.create() != nullptr, "create is the fifth member");
            expect (def.bindable.isEmpty(), "bindable is a defaulted trailing member");
        }

        beginTest ("the returned spec is a copy: mutating it leaves the registry alone");
        {
            render::ComponentRegistry registry;
            registry.add (probeDef());
            auto spec = registry.librarySpec();
            spec["schema"]["$defs"]["Probe"].getDynamicObject()->setProperty ("type", "array");
            spec["schema"]["$defs"]["Probe"]["properties"].getDynamicObject()->setProperty ("injected", true);

            const auto fresh = registry.librarySpec();
            expectEquals (fresh["schema"]["$defs"]["Probe"]["type"].toString(), juce::String ("object"));
            expect (! fresh["schema"]["$defs"]["Probe"]["properties"].hasProperty ("injected"), "no leak");
            expect (registry.find ("Probe", fresh) != nullptr, "find still matches");
        }

        beginTest ("add refuses a void propsSchema");
        {
            render::ComponentRegistry registry;
            auto bad = probeDef();
            bad.propsSchema = juce::var();
            registry.add (bad);
            expect (registry.find ("Probe", registry.librarySpec()) == nullptr, "not registered");
            expect (! registry.librarySpec()["components"].hasProperty ("Probe"), "not in the spec");

            registry.add (probeDef());
            registry.add (bad);
            expect (registry.find ("Probe", registry.librarySpec()) != nullptr, "the earlier def is kept");
        }

        beginTest ("a duplicate name replaces the earlier definition");
        {
            render::ComponentRegistry registry;
            registry.add (probeDef());
            auto second = probeDef (R"({"type":"object","properties":{"title":{"type":"string"}},"required":[]})");
            registry.add (second);
            const auto spec = registry.librarySpec();
            expectEquals (spec["components"]["Probe"]["signature"].toString(), juce::String ("Probe(title?: string)"));
            expectEquals ((int) spec["schema"]["properties"].getDynamicObject()->getProperties().size(), 1);
        }

        beginTest ("standardSchema equals the vendored $defs entry");
        {
            const auto vendored = embeddedStandardLibrary();
            expectEquals (juce::JSON::toString (render::ComponentRegistry::standardSchema ("Input"), true),
                          juce::JSON::toString (vendored["schema"]["$defs"]["Input"], true));
            expect (render::ComponentRegistry::standardSchema ("NoSuchComponent").isVoid(), "unknown name is void");
        }

        beginTest ("the standard signatures regenerate exactly, so $binding and ? are read correctly");
        {
            const auto vendored = embeddedStandardLibrary();
            render::ComponentRegistry registry;
            int count = 0;

            if (auto* components = vendored["components"].getDynamicObject())
            {
                for (const auto& c : components->getProperties())
                {
                    auto def = probeDef();
                    def.name = c.name.toString();
                    def.propsSchema = render::ComponentRegistry::standardSchema (def.name);
                    registry.add (std::move (def));
                    ++count;
                }
            }

            expectEquals (count, 82);
            const auto spec = registry.librarySpec();
            int mismatches = 0;

            for (const auto& c : vendored["components"].getDynamicObject()->getProperties())
            {
                const auto got = spec["components"][c.name]["signature"].toString();
                const auto want = c.value["signature"].toString();

                if (got != want)
                {
                    ++mismatches;
                    logMessage (c.name.toString() + "\n  want " + want + "\n  got  " + got);
                }
            }

            expectEquals (mismatches, 0);
            expect (lang::Library::fromJson (spec).has_value(), "the 82-component spec loads");
        }

        beginTest ("librarySpec carries ActionExpression and the $defs a registered schema refers to");
        {
            render::ComponentRegistry registry;
            auto def = probeDef();
            def.name = "Select";
            def.propsSchema = render::ComponentRegistry::standardSchema ("Select");
            registry.add (def);
            auto button = probeDef();
            button.name = "Button";
            button.propsSchema = render::ComponentRegistry::standardSchema ("Button");
            registry.add (button);

            const auto defs = registry.librarySpec()["schema"]["$defs"];
            expect (defs.hasProperty ("ActionExpression"), "ActionExpression carried");
            expect (defs.hasProperty ("SelectItem"), "SelectItem carried because Select refers to it");
            expect (! defs.hasProperty ("Stack"), "nothing else is carried");
        }

        beginTest ("an unregistered standard component is listed for the lang layer and never written into the exported spec (R12)");
        {
            render::ComponentRegistry registry;
            auto def = probeDef();
            def.name = "Select";
            def.propsSchema = render::ComponentRegistry::standardSchema ("Select");
            registry.add (def);

            const auto spec = registry.librarySpec();
            expect (registry.unregisteredComponents().contains ("SelectItem"), "SelectItem is a standard component nobody registered");
            expect (! spec["schema"].hasProperty ("x-unregistered-components"), "the exported schema has no x- key");
            expect (! juce::JSON::toString (spec).contains ("x-unregistered"), "nor anywhere else in the exported spec");
            expect (! spec["schema"]["properties"].hasProperty ("SelectItem"), "and it is still not a property of the exported schema");

            const auto slot = spec["schema"]["$defs"]["Select"]["properties"]["items"];
            const auto bare = lang::SchemaContext::fromSchema (spec["schema"]);
            const auto withExtra = lang::SchemaContext::fromSchema (spec["schema"], registry.unregisteredComponents());
            expect (slot.isObject(), "Select has an items slot");
            expect (! lang::isComponentOnlySlot (slot, bare), "from the exported schema alone it reads as data");
            expect (lang::isComponentOnlySlot (slot, withExtra), "with the registry's own list it is a component-only slot");
        }

        beginTest ("the default setSlotChildren adds children without owning them, and removes dropped ones");
        {
            ProbeComponent host;
            host.setSize (200, 100);
            juce::Component a, b;
            a.setSize (50, 20);
            b.setSize (50, 30);

            host.setSlotChildren ("children", { &a, nullptr, &b });   // a null entry is skipped
            expect (a.getParentComponent() == &host && b.getParentComponent() == &host, "both mounted");
            expectEquals (a.getY(), 0);
            expectEquals (b.getY(), 20);
            expectEquals (a.getWidth(), 200);

            host.setSlotChildren ("children", { &b });
            expect (a.getParentComponent() == nullptr, "dropped child removed");
            expectEquals (b.getY(), 0);
        }
    }
};

static RegistryTests registryTests;

struct FormValidationTests : juce::UnitTest
{
    FormValidationTests() : juce::UnitTest ("FormValidation", "render") {}

    void runTest() override
    {
        beginTest ("a required field fails when empty and passes when filled");
        {
            render::FormValidation validation;
            juce::var value ("");
            juce::String shown ("untouched");
            validation.registerField ("name", schemaOf (R"({"required":true})"), [&] { return value; },
                                      [&] (const juce::String& error) { shown = error; });

            expect (! validation.validateForm(), "empty fails");
            expectEquals (shown, juce::String ("This field is required"));

            value = "x";
            expect (validation.validateForm(), "filled passes");
            expectEquals (shown, juce::String());
        }

        beginTest ("each field shows its own error and every field is checked");
        {
            render::FormValidation validation;
            juce::String a, b;
            validation.registerField ("a", schemaOf (R"({"minLength":3})"), [] { return juce::var ("ab"); }, [&] (const juce::String& e) { a = e; });
            validation.registerField ("b", schemaOf (R"({"email":true})"), [] { return juce::var ("nope"); }, [&] (const juce::String& e) { b = e; });
            expect (! validation.validateForm());
            expectEquals (a, juce::String ("Must be at least 3 characters"));
            expectEquals (b, juce::String ("Please enter a valid email"));
        }

        beginTest ("messages follow the reference, with numbers printed like JavaScript");
        {
            const auto message = [] (const char* rules, const juce::var& value)
            {
                juce::String shown;
                render::FormValidation validation;
                validation.registerField ("f", schemaOf (rules), [value] { return value; }, [&] (const juce::String& e) { shown = e; });
                validation.validateForm();
                return shown;
            };

            expectEquals (message (R"({"min":8})", 3), juce::String ("Must be at least 8"));
            expectEquals (message (R"({"max":1.5})", 3), juce::String ("Must be no more than 1.5"));
            expectEquals (message (R"({"maxLength":2})", juce::var ("abc")), juce::String ("Must be no more than 2 characters"));
            expectEquals (message (R"({"numeric":true})", juce::var ("abc")), juce::String ("Must be a number"));
            expectEquals (message (R"({"url":true})", juce::var ("abc")), juce::String ("Please enter a valid URL"));
            expectEquals (message (R"({"pattern":"^a"})", juce::var ("bcd")), juce::String ("Invalid format"));
        }

        beginTest ("an unregistered field is no longer validated");
        {
            render::FormValidation validation;
            validation.registerField ("a", schemaOf (R"({"required":true})"), [] { return juce::var(); }, [] (const juce::String&) {});
            expect (! validation.validateForm());
            validation.unregisterField ("a");
            expect (validation.validateForm(), "no fields: valid");
        }
    }
};

static FormValidationTests formValidationTests;
