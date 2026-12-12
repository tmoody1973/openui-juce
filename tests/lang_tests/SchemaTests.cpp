#include <openui_juce/openui_juce.h>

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
    }
};

static SchemaTests schemaTests;
