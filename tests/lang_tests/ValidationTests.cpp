#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class ValidationTests final : public juce::UnitTest
{
public:
    ValidationTests() : juce::UnitTest ("Validation", "lang") {}

    void runTest() override
    {
        struct Row { const char* rules; const char* value; bool valid; };

        // The 19 cases of spec/fixtures/1.0/state/005-validation-rules/validation.json.
        const Row fixtureRows[] = {
        { R"({"required": true})", R"("")", false },
        { R"({"required": true})", R"([])", false },
        { R"({"required": true})", R"("x")", true },
        { R"({"email": true})", R"("a@b.co")", true },
        { R"({"email": true})", R"("a b@c.d")", false },
        { R"({"email": true})", R"("")", true },
        { R"({"url": true})", R"("https://openui.com/x")", true },
        { R"({"url": true})", R"("openui.com")", false },
        { R"({"numeric": true})", R"("12abc")", true },
        { R"({"numeric": true})", R"("abc")", false },
        { R"({"numeric": true})", R"(3)", true },
        { R"({"minLength": 3})", R"("ab")", false },
        { R"({"minLength": 3})", R"([])", true },
        { R"({"maxLength": 3})", R"("abcd")", false },
        { R"({"min": 5})", R"(4)", false },
        { R"({"max": 5})", R"(5)", true },
        { R"({"pattern": "^[A-Z]{2}\\d{3}$"})", R"("AB123")", true },
        { R"({"pattern": "^[A-Z]{2}\\d{3}$"})", R"("ab123")", false },
        { R"({"required": true, "email": true})", R"("nope")", false },
        };

        beginTest ("the 19 fixture cases");
        int n = 0;

        for (const auto& row : fixtureRows)
        {
            const auto rules = juce::JSON::parse (row.rules);
            const auto value = juce::JSON::parse (juce::String ("{\"v\":") + row.value + "}")["v"];   // JUCE parses only objects and arrays at top level
            expect ((! firstFailingRule (value, rules).has_value()) == row.valid,
                    juce::String ("case ") + juce::String (n) + ": " + row.rules + " on " + row.value);
            ++n;
        }

        expectEquals (n, 19);

        beginTest ("the first failing rule is named, in key order");
        const auto both = juce::JSON::parse (R"({"required":true,"email":true})");
        expect (firstFailingRule ("nope", both) == juce::String ("email"));
        expect (firstFailingRule ("", both) == juce::String ("required"));

        beginTest ("numeric: blank fails, parseFloat prefixes and Infinity pass");
        const auto numeric = juce::JSON::parse (R"({"numeric":true})");
        expect (firstFailingRule ("  ", numeric).has_value());
        expect (! firstFailingRule (" 12abc", numeric).has_value());
        expect (! firstFailingRule ("Infinity", numeric).has_value());
        expect (! firstFailingRule ("-.5e2x", numeric).has_value());
        expect (firstFailingRule ("e5", numeric).has_value());

        beginTest ("min and max: a string reads as ECMAScript parseFloat (Task 6 ruling)");
        const auto min20 = juce::JSON::parse (R"({"min":20})");
        expect (firstFailingRule ("12abc", min20) == juce::String ("min"), "parseFloat (\"12abc\") is 12");
        expect (! firstFailingRule ("25px", min20).has_value());
        expect (firstFailingRule (" 12", min20) == juce::String ("min"), "leading whitespace is skipped");
        expect (! firstFailingRule ("abc", min20).has_value(), "spec 5.4 numeric: parseFloat (\"abc\") is NaN, and NaN < 20 is false");
        expect (firstFailingRule ("Infinity!", juce::JSON::parse (R"({"max":5})")) == juce::String ("max"));

        beginTest ("a bad pattern does not throw and passes");
        expect (! firstFailingRule ("x", juce::JSON::parse (R"({"pattern":"("})")).has_value());
    }
};

static ValidationTests validationTests;
