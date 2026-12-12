#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class SerializerTests final : public juce::UnitTest
{
public:
    SerializerTests() : juce::UnitTest ("Serializer", "lang") {}

    Evaluated run (const juce::String& text, const Library& lib)
    {
        StreamParser p;
        p.push (text);
        p.end();
        return evaluate (p.snapshot(), lib, {});
    }

    void runTest() override
    {
        auto lib = Library::fromJson (juce::JSON::parse (R"json({
          "root": "Stack",
          "components": { "Input": { "signature": "Input(name: string, value?: $binding<string>)" } },
          "schema": {
            "properties": { "Stack": {}, "Card": {}, "Text": {}, "Input": {}, "Col": {} },
            "$defs": {
              "Stack": { "properties": { "children": {}, "direction": {} }, "required": ["children"] },
              "Card":  { "properties": { "title": {}, "children": {} }, "required": ["title"] },
              "Text":  { "properties": { "text": {}, "variant": {} }, "required": ["text"] },
              "Input": { "properties": { "name": {}, "value": {} }, "required": ["name"] },
              "Col":   { "properties": { "label": {}, "data": {} }, "required": ["label"] }
            }
          }
        })json"));
        expect (lib.has_value());

        const juce::String program =
            "root = Stack([header, Card(\"Details\", [Text(\"say \\\"hi\\\"\\n\\ttab \\\\ end\"), Input(\"q\", $query)]), "
            "Col(\"n\", [1, -2.5, null, {a: 1, \"b c\": [true]}])], \"column\")\n"
            "header = Text(\"Title\", \"heading\")\n"
            "$query = \"x\"";

        beginTest ("serialize, parse again: the same canonical root");
        const auto first = run (program, *lib);
        const auto text = serializeProgram (first, *lib);
        const auto again = run (text, *lib);
        const auto json = [] (const juce::var& v) { return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none)); };
        expect (text.isNotEmpty(), "serialized text is empty");
        expectEquals (json (toCanonical (again)["root"]), json (toCanonical (first)["root"]), text);

        beginTest ("root first, named components as their own statements, state last");
        expect (text.startsWith ("root = Stack("), text);
        expect (text.contains ("\nheader = Text(\"Title\", \"heading\")"), text);
        expect (text.trimEnd().endsWith ("$query = \"x\""), text);

        beginTest ("trailing optional nulls are trimmed");
        expect (! text.contains ("null)"), text);

        beginTest ("review 10: Infinity, -Infinity and the keys \"true\" and \"null\" survive a round trip");
        const auto tricky = run ("root = Stack([Col(\"n\", [1e999, -1e999, {\"true\": 1, \"null\": 2, \"false\": 3, ok: 4}])])", *lib);
        const auto trickyText = serializeProgram (tricky, *lib);
        const auto trickyAgain = run (trickyText, *lib);
        expectEquals (json (toCanonical (trickyAgain)["root"]), json (toCanonical (tricky)["root"]), trickyText);
        expect (trickyAgain.errors.empty(), trickyText);
        // The canonical form writes non-finite numbers as null, so the round trip alone cannot catch a serializer that does too.
        // "-1e999" contains "1e999": take the negative out before looking for the positive one.
        expect (trickyText.contains ("-1e999") && trickyText.replace ("-1e999", {}).contains ("1e999"), trickyText);
    }
};

static SerializerTests serializerTests;
