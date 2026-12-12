#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class StoreTests final : public juce::UnitTest
{
public:
    StoreTests() : juce::UnitTest ("Store", "lang") {}

    void runTest() override
    {
        beginTest ("touchedValueSurvivesNewDefaults");
        {
            Store s;
            s.applyDefaults (juce::JSON::parse (R"({"$q": "", "$a": 1})"));
            s.set ("$q", "late");
            s.applyDefaults (juce::JSON::parse (R"({"$q": "x", "$a": 2})"));
            expectEquals (s.get ("$q").toString(), juce::String ("late"));
            expectEquals ((int) s.get ("$a"), 2);   // untouched takes the new default
        }

        beginTest ("resetReturnsKeyToUntouched");
        {
            Store s;
            s.applyDefaults (juce::JSON::parse (R"({"$q": "a"})"));
            s.set ("$q", "typed");
            s.reset ("$q", "a");
            expectEquals (s.get ("$q").toString(), juce::String ("a"));
            s.applyDefaults (juce::JSON::parse (R"({"$q": "b"})"));
            expectEquals (s.get ("$q").toString(), juce::String ("b"));
        }

        beginTest ("keysNeverDeletedAndOrderKept");
        {
            Store s;
            s.applyDefaults (juce::JSON::parse (R"({"$b": 1, "$a": 2})"));
            s.applyDefaults (juce::JSON::parse (R"({"$c": 3})"));
            expect (s.get ("$gone").isVoid());
            expectEquals (juce::JSON::toString (s.values(), true), juce::String (R"({"$b": 1, "$a": 2, "$c": 3})"));
        }

        beginTest ("persistedBeatsDefaultsAndMarksTouched");
        {
            Store s;
            s.applyPersisted (juce::JSON::parse (R"({"$q": "saved"})"));
            s.applyDefaults (juce::JSON::parse (R"({"$q": "dflt"})"));
            expectEquals (s.get ("$q").toString(), juce::String ("saved"));
        }

        beginTest ("formStateNamedForm");   // state/003
        {
            Store s;
            s.setField ("contact", "email", "input", "a@b.co");
            expectEquals (juce::JSON::toString (s.formState ("contact"), true),
                          juce::String (R"({"contact": {"email": {"value": "a@b.co", "componentType": "input"}}})"));
        }

        beginTest ("formStatePageLevel");   // state/004
        {
            Store s;
            s.setField ("", "note", "input", "rush");
            expectEquals (juce::JSON::toString (s.formState (""), true),
                          juce::String (R"({"note": {"value": "rush", "componentType": "input"}})"));
        }

        beginTest ("formStateVarsPlain");   // actions/004
        {
            Store s;
            s.applyDefaults (juce::JSON::parse (R"({"$note": "old"})"));
            s.set ("$note", "new");
            expectEquals (juce::JSON::toString (s.formState (""), true), juce::String (R"({"$note": "new"})"));
        }

        beginTest ("formStateMixesVarsAndFieldsAndUpdatesInPlace");
        {
            Store s;
            s.set ("$n", 1);
            s.setField ("", "note", "input", "a");
            s.setField ("", "note", "input", "b");
            expectEquals (juce::JSON::toString (s.formState (""), true),
                          juce::String (R"({"$n": 1, "note": {"value": "b", "componentType": "input"}})"));
            expectEquals (juce::JSON::toString (s.formState ("none"), true), juce::String ("{}"));
        }

        // Spec 6.3: outside a form, formState is page $vars + page-level fields only.
        // The reference sends the whole store; owner chose the spec (2026-12-12).
        beginTest ("formStateOutsideFormOmitsNamedFormFields");
        {
            Store s;
            s.set ("$n", 1);
            s.setField ("", "note", "input", "a");
            s.setField ("contact", "email", "input", "a@b.co");
            expectEquals (juce::JSON::toString (s.formState (""), true),
                          juce::String (R"({"$n": 1, "note": {"value": "a", "componentType": "input"}})"));
            expectEquals (juce::JSON::toString (s.formState ("contact"), true),
                          juce::String (R"({"contact": {"email": {"value": "a@b.co", "componentType": "input"}}})"));
        }
    }
};

static StoreTests storeTests;
