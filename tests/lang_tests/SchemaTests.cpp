#include "RuntimeTestSupport.h"

using namespace openui::lang;

class SchemaTests final : public juce::UnitTest
{
public:
    SchemaTests() : juce::UnitTest ("Schema", "lang") {}

    void runTest() override
    {
        auto lib = juce::JSON::parse (juce::File (OPENUI_FIXTURES_DIR).getChildFile ("library.json"));
        const auto schema = lib["schema"];
        const auto defs = SchemaContext::fromSchema (schema);
        const auto rawDefs = schema["$defs"];
        auto prop = [&] (const char* component, const char* name) { return rawDefs[component]["properties"][name]; };

        beginTest ("enum: purple misfits Tag.color, green fits");
        const auto color = prop ("Tag", "color");
        expect (color.isObject(), "Tag.color exists in the library");
        expect (! fitsSchema ("purple", color, defs));
        expect (fitsSchema ("green", color, defs));

        beginTest ("$ref to a component fits a ComponentValue of that type only");
        const auto cardChildren = prop ("Card", "children");
        const juce::var text (new ComponentValue ("Text", "t"));
        const juce::var tag (new ComponentValue ("Tag", "g"));
        expect (fitsSchema (juce::Array<juce::var> { text, tag }, cardChildren, defs));
        expect (! fitsSchema (juce::Array<juce::var> { juce::var (5) }, cardChildren, defs));
        expect (! fitsSchema (juce::Array<juce::var> { juce::var ("plain") }, cardChildren, defs));
        expect (! fitsSchema (juce::Array<juce::var> { juce::var (new ComponentValue ("Nope", "n")) }, cardChildren, defs));

        beginTest ("a component slot rejects object literals and the action slot is not component-only");
        const auto literal = juce::JSON::parse (R"({ "text": "x" })");
        expect (! fitsSchema (juce::Array<juce::var> { literal }, cardChildren, defs));
        expect (! isComponentOnlySlot (prop ("Button", "action"), defs));

        beginTest ("an ActionValue fits a $ref to ActionExpression or to a library action");
        auto* step = new ActionValue();
        step->steps.push_back ({ "OpenUrl", { "https://openui.com" }, {}, nullptr, false });
        const juce::var action (step);
        expect (fitsSchema (action, prop ("Button", "action"), defs));
        expect (fitsSchema (action, juce::JSON::parse (R"({ "$ref": "#/$defs/CopyToClipboard" })"), defs));
        expect (fitsSchema (action, prop ("Button", "share"), defs));
        expect (! fitsSchema (action, juce::JSON::parse (R"({ "$ref": "#/$defs/Text" })"), defs));
        expect (! fitsSchema ("go", prop ("Button", "action"), defs));

        beginTest ("action slots: Button.action and Button.share; not Button.label or Card.children");
        expect (isActionSlot (prop ("Button", "action"), defs));
        expect (isActionSlot (prop ("Button", "share"), defs));
        expect (! isActionSlot (prop ("Button", "label"), defs));
        expect (! isActionSlot (cardChildren, defs));

        beginTest ("slot shape: Card.children and Stack.children are component-only lists");
        expect (isListSchema (cardChildren));
        expect (isComponentOnlySlot (cardChildren, defs));
        expect (isComponentOnlySlot (prop ("Stack", "children"), defs));
        expect (! isComponentOnlySlot (prop ("Tag", "text"), defs));
        expect (! isListSchema (prop ("Tag", "text")));

        beginTest ("integer rejects 1.5, accepts 2; number accepts both");
        const auto integer = juce::JSON::parse (R"({ "type": "integer" })");
        expect (! fitsSchema (1.5, integer, defs));
        expect (fitsSchema (2, integer, defs));
        expect (fitsSchema (2.0, integer, defs));
        expect (fitsSchema (1.5, juce::JSON::parse (R"({ "type": "number" })"), defs));

        beginTest ("anyOf string|null accepts void; type lists");
        const auto nullable = juce::JSON::parse (R"({ "anyOf": [ { "type": "string" }, { "type": "null" } ] })");
        expect (fitsSchema (juce::var(), nullable, defs));
        expect (fitsSchema ("x", nullable, defs));
        expect (! fitsSchema (3, nullable, defs));
        const auto listed = juce::JSON::parse (R"({ "type": ["string", "boolean"] })");
        expect (fitsSchema (true, listed, defs) && fitsSchema ("s", listed, defs) && ! fitsSchema (1, listed, defs));

        beginTest ("const, properties, required");
        expect (fitsSchema ("a", juce::JSON::parse (R"({ "const": "a" })"), defs));
        expect (! fitsSchema ("b", juce::JSON::parse (R"({ "const": "a" })"), defs));
        const auto obj = juce::JSON::parse (R"({ "type": "object", "properties": { "n": { "type": "number" } }, "required": ["n"] })");
        expect (fitsSchema (juce::JSON::parse (R"({ "n": 1 })"), obj, defs));
        expect (! fitsSchema (juce::JSON::parse (R"({ "n": "x" })"), obj, defs));
        expect (! fitsSchema (juce::JSON::parse (R"({})"), obj, defs));

        beginTest ("unknown keywords fit anything; a $ref loop terminates");
        const auto fmt = juce::JSON::parse (R"({ "format": "date" })");
        expect (fitsSchema ("anything", fmt, defs) && fitsSchema (7, fmt, defs) && fitsSchema (juce::var(), fmt, defs));
        const SchemaContext loopDefs { juce::JSON::parse (R"({ "A": { "$ref": "#/$defs/B" }, "B": { "$ref": "#/$defs/A" } })"), {}, {} };
        expect (fitsSchema ("x", juce::JSON::parse (R"({ "$ref": "#/$defs/A" })"), loopDefs));

        // Task 4b (spec 8.2 missing-required): the vendor library lists defaulted props as required,
        // so a nested object without them must fit and receive the default.
        const auto standardJson = juce::JSON::parse (juce::String::fromUTF8 (openui::embedded::standardLibraryJson, openui::embedded::standardLibraryJsonSize));
        const auto standardDefs = SchemaContext::fromSchema (standardJson["schema"]);
        const auto rowSchema = standardJson["schema"]["$defs"]["EntityList"]["properties"]["rows"]["items"];
        expect (rowSchema.isObject(), "the standard library has the EntityList row schema");

        beginTest ("nestedRequiredWithDefaultFits");
        expect (fitsSchema (juce::JSON::parse (R"({ "left": "A", "right": "1" })"), rowSchema, standardDefs));

        beginTest ("nestedRequiredWithoutDefaultStillFails");
        expect (! fitsSchema (juce::JSON::parse (R"({ "right": "1" })"), rowSchema, standardDefs));
        expect (! fitsSchema (juce::JSON::parse (R"({ "left": "A", "right": 5 })"), rowSchema, standardDefs), "a wrong left (no default) still misfits");
        expect (! fitsSchema (juce::JSON::parse (R"({ "left": null, "right": "1" })"), rowSchema, standardDefs), "a null left (no default) still misfits");

        beginTest ("nestedMisfitOrNullWithDefaultFitsAndTakesDefault");
        {
            const auto wrong = juce::JSON::parse (R"({ "left": "A", "right": "1", "rightVariant": "bold" })");
            const auto nul = juce::JSON::parse (R"({ "left": "A", "right": "1", "rightVariant": null })");
            expect (fitsSchema (wrong, rowSchema, standardDefs) && fitsSchema (nul, rowSchema, standardDefs));
            expectEquals (fillSchemaDefaults (wrong, rowSchema, standardDefs)["rightVariant"].toString(), juce::String ("text"));
            expectEquals (fillSchemaDefaults (nul, rowSchema, standardDefs)["rightVariant"].toString(), juce::String ("text"));
            expectEquals (wrong["rightVariant"].toString(), juce::String ("bold"), "the argument is not written to");
        }

        beginTest ("fillSchemaDefaults returns the same object when nothing needs filling");
        {
            const auto rowsSchema = standardJson["schema"]["$defs"]["EntityList"]["properties"]["rows"];
            const auto full = juce::JSON::parse (R"([{ "left": "A", "right": "1", "rightVariant": "number" }])");
            expect (fillSchemaDefaults (full, rowsSchema, standardDefs).getArray() == full.getArray(), "array");
            expect (fillSchemaDefaults (full[0], rowSchema, standardDefs).getDynamicObject() == full[0].getDynamicObject(), "object");
            const auto partial = juce::JSON::parse (R"([{ "left": "A", "right": "1" }])");
            expect (fillSchemaDefaults (partial, rowsSchema, standardDefs).getArray() != partial.getArray(), "a fill makes a new array");
        }

        beginTest ("EditableTable columns take key and header defaults");
        {
            const auto columns = standardJson["schema"]["$defs"]["EditableTable"]["properties"]["columns"];
            const auto cols = juce::JSON::parse (R"([{ "type": "text" }])");
            expect (fitsSchema (cols, columns, standardDefs));
            const auto filled = fillSchemaDefaults (cols, columns, standardDefs);
            expectEquals (filled[0]["key"].toString(), juce::String ("default"));
            expect (filled[0].getDynamicObject()->hasProperty ("header") && filled[0]["header"].toString().isEmpty());
            expect (! fitsSchema (juce::JSON::parse (R"([{ "key": "k" }])"), columns, standardDefs), "type has no default");
        }

        beginTest ("nestedDefaultIsFilled");
        {
            const auto standard = Library::fromJson (standardJson);
            expect (standard.has_value());

            if (standard.has_value())
            {
                runtime_tests::RecordingProvider tools;
                Runtime rt (*standard, {}, tools);
                rt.push ("root = EntityList([{ left: \"A\", right: \"1\" }, { left: \"B\", right: \"2\", rightVariant: \"number\" }], \"default\", "
                         "{ left: \"H\", right: \"V\" })\n");
                rt.end();
                const auto root = rt.current().root;
                expectEquals (root["rows"].size(), 2, "both rows kept");
                expectEquals (root["rows"][0]["rightVariant"].toString(), juce::String ("text"), "row 0 gets the default");
                expectEquals (root["rows"][1]["rightVariant"].toString(), juce::String ("number"), "a written value is kept");
                expectEquals (root["header"]["rightVariant"].toString(), juce::String ("text"), "the header object is filled too");

                runtime_tests::RecordingProvider tools2;
                Runtime bad (*standard, {}, tools2);
                bad.push ("root = EntityList([{ right: \"1\" }, { left: \"B\", right: \"2\" }])\n");
                bad.end();
                expectEquals (bad.current().root["rows"].size(), 1, "an item missing left (no default) is still dropped");

                runtime_tests::RecordingProvider tools3;
                Runtime ref (*standard, {}, tools3);
                ref.push ("root = EntityList([r1, { left: \"B\", right: \"2\", rightVariant: \"bold\" }, { left: \"C\", right: \"3\", rightVariant: null }])\n"
                          "r1 = { left: \"A\", right: \"1\" }\n");
                ref.end();
                const auto refRoot = ref.current().root;
                expectEquals (refRoot["rows"].size(), 3, "a misfit or null variant keeps the row");
                expectEquals (refRoot["rows"][0]["rightVariant"].toString(), juce::String ("text"), "a row held in its own statement is filled");
                expectEquals (refRoot["rows"][1]["rightVariant"].toString(), juce::String ("text"), "a misfit variant takes the default");
                expectEquals (refRoot["rows"][2]["rightVariant"].toString(), juce::String ("text"), "a null variant takes the default");

                runtime_tests::RecordingProvider tools4;
                Runtime own (*standard, {}, tools4);
                own.push ("root = Stack([EntityList([r1]), TextContent(r1.rightVariant ? \"has\" : \"none\")])\nr1 = { left: \"A\", right: \"1\" }\n");
                own.end();
                const auto ownRoot = own.current().root;
                expectEquals (ownRoot["children"][0]["rows"][0]["rightVariant"].toString(), juce::String ("text"), "the list copy is filled");
                expectEquals (ownRoot["children"][1]["text"].toString(), juce::String ("none"), "r1's own value is unchanged");
            }
        }
    }
};

static SchemaTests schemaTests;
