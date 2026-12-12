#include "../fixture_runner/Compare.h"

namespace
{
    juce::var json (const char* text)
    {
        auto parsed = juce::JSON::parse (juce::String (text));
        jassert (! parsed.isVoid());
        return parsed;
    }

    using openui::fixtures::compareCanonical;
}

class CompareTests final : public juce::UnitTest
{
public:
    CompareTests() : juce::UnitTest ("Compare", "fixtures") {}

    void runTest() override
    {
        beginTest ("errors are a multiset: one actual entry does not satisfy two expected");
        expect (! compareCanonical (json (R"({"errors":[{"code":"a","statementId":"x"}]})"),
                                    json (R"({"errors":[{"code":"a","statementId":"x"},{"code":"a","statementId":"x"}]})")).pass);

        beginTest ("errors: an expected entry without statementId matches any statement");
        expect (compareCanonical (json (R"({"errors":[{"code":"no-root","statementId":"page"}]})"),
                                  json (R"({"errors":[{"code":"no-root"}]})")).pass);

        beginTest ("errors: an extra actual error fails");
        expect (! compareCanonical (json (R"({"errors":[{"code":"a","statementId":"x"},{"code":"b","statementId":"y"}]})"),
                                    json (R"({"errors":[{"code":"a","statementId":"x"}]})")).pass);

        beginTest ("orphans and unresolved are sets");
        expect (compareCanonical (json (R"({"orphans":["a","b"],"unresolved":["c","d"]})"),
                                  json (R"({"orphans":["b","a"],"unresolved":["d","c"]})")).pass);
        expect (! compareCanonical (json (R"({"orphans":["a"]})"),
                                    json (R"({"orphans":["a","b"]})")).pass);

        beginTest ("numbers compare by value");
        expect (compareCanonical (json (R"({"root":{"type":"Metric","props":{"value":1}}})"),
                                  json (R"({"root":{"type":"Metric","props":{"value":1.0}}})")).pass);

        beginTest ("keys absent from expected are not compared");
        expect (compareCanonical (json (R"({"root":null,"state":{"$x":1}})"),
                                  json (R"({"root":null})")).pass);

        beginTest ("a key in expected but missing from actual fails");
        expect (! compareCanonical (json (R"({"root":null})"),
                                    json (R"({"root":null,"incomplete":false})")).pass);

        beginTest ("arrays are ordered outside the set keys");
        expect (! compareCanonical (json (R"({"statements":["a","b"]})"),
                                    json (R"({"statements":["b","a"]})")).pass);

        beginTest ("a root mismatch reports the JSON path");
        auto result = compareCanonical (json (R"({"root":{"type":"Text","props":{"text":"hi"}}})"),
                                        json (R"({"root":{"type":"Text","props":{"text":"HI"}}})"));
        expect (! result.pass);
        expect (result.why.contains ("/root/props/text"), result.why);
    }
};

static CompareTests compareTests;
