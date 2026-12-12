#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class StandardLibraryTests final : public juce::UnitTest
{
public:
    StandardLibraryTests() : juce::UnitTest ("Standard library", "lang") {}

    void runTest() override
    {
        beginTest ("the embedded library loads with its 82 components");
        const auto lib = Library::fromJson (juce::JSON::parse (juce::String::fromUTF8 (openui::embedded::standardLibraryJson, openui::embedded::standardLibraryJsonSize)));
        expect (lib.has_value(), "embedded library.json loads through Library::fromJson");

        if (! lib.has_value())
            return;

        const auto names = lib->componentNames();
        expectEquals (names.size(), 82);

        for (const char* name : { "Stack", "Input", "Slider", "CheckBoxItem", "OptionCard", "DatePicker" })
            expect (names.contains (name), juce::String ("has ") + name);

        expectEquals (lib->rootComponent(), juce::String ("Stack"));

        beginTest ("Input lists its props in signature order, value bindable");
        const auto* input = lib->findComponent ("Input");
        expect (input != nullptr, "Input exists");

        if (input == nullptr)
            return;

        juce::StringArray order;
        for (const auto& p : input->props)
            order.add (p.name);

        expectEquals (order.joinIntoString (","), juce::String ("name,placeholder,type,rules,value"));
        expect (! input->props.empty() && input->props.back().bindable, "value is bindable");

        beginTest ("the Lucide zip is embedded and starts with a zip header");
        expect (openui::embedded::lucideZipSize > 4);
        expect (openui::embedded::lucideZip[0] == 'P' && openui::embedded::lucideZip[1] == 'K');
    }
};

static StandardLibraryTests standardLibraryTests;
