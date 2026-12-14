// Task 3.6 fix round 3: unit coverage for the component-only slot rules the card blocks rely on (spec 8.4).
// 1. Which slots are component-only (ae7e420), including the mixed ContextCardItem.title slot.
// 2. A list-of-slides slot (9ed1219), and that one bad element drops only itself, not the slide.
// 3. A standard component the host did not register stays a component to a slot that lists it, through an
//    internal argument and never through the exported schema (R12).

#include <openui_juce/openui_juce.h>

using namespace openui::lang;

namespace
{
    juce::var cardSlotStandard()
    {
        return juce::JSON::parse (juce::String::fromUTF8 (openui::embedded::standardLibraryJson, openui::embedded::standardLibraryJsonSize));
    }

    juce::var cardSlotProp (const juce::var& library, const char* component, const char* prop)
    {
        return library["schema"]["$defs"][component]["properties"][prop];
    }
}

class CardSlotTests final : public juce::UnitTest
{
public:
    CardSlotTests() : juce::UnitTest ("Card slots", "lang") {}

    void runTest() override
    {
        const auto library = cardSlotStandard();
        const auto ctx = SchemaContext::fromSchema (library["schema"]);

        beginTest ("component-only classification: lists of components, lists of slides, a single Button");
        expect (isComponentOnlySlot (cardSlotProp (library, "Card", "children"), ctx));
        expect (isComponentOnlySlot (cardSlotProp (library, "Modal", "children"), ctx));
        expect (isComponentOnlySlot (cardSlotProp (library, "CompositeCardItem", "body"), ctx));
        expect (isComponentOnlySlot (cardSlotProp (library, "Carousel", "children"), ctx), "slides: a list whose items are lists of components");

        beginTest ("component-only classification: data slots, and a mixed string | Tag slot, are not component-only");
        expect (! isComponentOnlySlot (cardSlotProp (library, "CardHeader", "title"), ctx));
        expect (! isComponentOnlySlot (cardSlotProp (library, "ContextCardItem", "body"), ctx));
        const auto title = cardSlotProp (library, "ContextCardItem", "title");
        expect (title.isObject(), "ContextCardItem.title is in the library");
        expect (! isComponentOnlySlot (title, ctx), "string | Tag mixes data with a component");

        beginTest ("a mixed slot keeps accepting data, and still accepts the component");
        expect (fitsSlot ("plain text", title, ctx, isComponentOnlySlot (title, ctx), true));
        expect (fitsSlot (juce::var (new ComponentValue ("Tag", "t")), title, ctx, false, true));
        expect (! fitsSlot (juce::var (5), title, ctx, false, true), "a number is neither");

        beginTest ("a component-only slot takes components and nothing else");
        const auto body = cardSlotProp (library, "Card", "children");
        const juce::var text (new ComponentValue ("TextContent", "a"));
        expect (fitsSlot (text, body["items"], ctx, true, true));
        expect (! fitsSlot (juce::var ("text"), body["items"], ctx, true, true));

        beginTest ("a list-of-slides slot: every element of every slide is a component, void elements pass");
        const auto slides = cardSlotProp (library, "Carousel", "children");
        const juce::var slideOk (juce::Array<juce::var> { text, text });
        const juce::var slideBad (juce::Array<juce::var> { text, juce::var (5) });
        expect (fitsSlot (juce::Array<juce::var> { slideOk, slideOk }, slides, ctx, true, true));
        expect (! fitsSlot (juce::Array<juce::var> { slideOk, slideBad }, slides, ctx, true, true), "one bad element fails the whole value");
        expect (fitsSlot (juce::Array<juce::var> { juce::var (juce::Array<juce::var> { text, juce::var() }) }, slides, ctx, true, true));

        beginTest ("Carousel: a bad element is dropped, its slide and the other slides stay (spec 8.4)");
        {
            const auto lib = Library::fromJson (library);
            expect (lib.has_value());

            if (lib.has_value())
            {
                runtime_tests_noTools tools;
                Runtime rt (*lib, {}, tools);
                rt.push ("root = Carousel([[TextContent(\"a\"), 5, TextContent(\"b\")], [TextContent(\"c\")], [7]])\n");
                rt.end();
                const auto root = rt.current().root;
                const auto kids = root["children"];
                expectEquals (kids.size(), 3, "all three slides stay");
                expectEquals (kids[0].size(), 2, "the slide keeps its two components, the number is dropped");
                expectEquals (kids[0][0]["text"].toString(), juce::String ("a"));
                expectEquals (kids[0][1]["text"].toString(), juce::String ("b"));
                expectEquals (kids[1].size(), 1);
                expectEquals (kids[2].size(), 0, "a slide of only bad elements stays, empty");

                int mismatches = 0;
                juce::StringArray paths;

                for (const auto& d : rt.current().errors)
                    if (d.code == "type-mismatch")
                    {
                        ++mismatches;
                        paths.add (d.path);
                    }

                expectEquals (mismatches, 2, "one type-mismatch per dropped element");
                expect (paths.contains ("/children/0/1") && paths.contains ("/children/2/0"), "reported at the element: " + paths.joinIntoString (","));
            }
        }

        beginTest ("an unregistered standard component stays a component to a slot that lists it, by an internal argument only");
        {
            // The registry's export shape: Widget is defined and referred to, but not in `properties`.
            const auto spec = juce::JSON::parse (R"json({
              "root": "Stack",
              "schema": {
                "properties": { "Stack": { "$ref": "#/$defs/Stack" }, "Gadget": { "$ref": "#/$defs/Gadget" } },
                "$defs": {
                  "Stack":  { "type": "object", "properties": { "children": { "type": "array", "items": { "anyOf": [ { "$ref": "#/$defs/Gadget" }, { "$ref": "#/$defs/Widget" } ] } } } },
                  "Gadget": { "type": "object", "properties": { "label": { "type": "string" } } },
                  "Widget": { "type": "object", "properties": { "label": { "type": "string" } } }
                }
              }
            })json");
            const auto slot = spec["schema"]["$defs"]["Stack"]["properties"]["children"];

            expect (! isComponentOnlySlot (slot, SchemaContext::fromSchema (spec["schema"])), "without the host's list, Widget is data and the slot is mixed");
            expect (isComponentOnlySlot (slot, SchemaContext::fromSchema (spec["schema"], { "Widget" })), "with it, every branch is a component");
            expect (! spec["schema"].hasProperty ("x-unregistered-components"), "the schema the host exports has no x- key");
            expect (! cardSlotStandard()["schema"].hasProperty ("x-unregistered-components"));

            const auto lib = Library::fromJson (spec, { "Widget" });
            expect (lib.has_value());
            expect (lib.has_value() && isComponentOnlySlot (slot, lib->schema()), "Library::fromJson passes it through");
        }
    }

private:
    struct runtime_tests_noTools final : ToolProvider
    {
        juce::StringArray toolNames() const override  { return {}; }
        void call (const juce::String&, const juce::var&, std::function<void (ToolResult)> done) override  { done ({}); }
    };
};

static CardSlotTests cardSlotTests;
