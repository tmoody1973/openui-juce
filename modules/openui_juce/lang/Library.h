#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <optional>
#include <vector>

namespace openui::lang
{
    struct PropSpec
    {
        juce::String name;
        bool required = false;
        bool bindable = false;   // signature prints `$binding<...>` (prompt.md 2.3)
        juce::var schema;
    };

    /** A component, custom function or custom action: its params in positional order. */
    struct CallSpec
    {
        juce::String name;
        std::vector<PropSpec> props;
    };

    /** A LibrarySpec (prompt.md section 2). Positional order is the key order of `properties`. */
    class Library
    {
    public:
        static std::optional<Library> fromJson (const juce::var& spec);

        const juce::String& rootComponent() const  { return root; }
        const CallSpec* findComponent (const juce::String& name) const;
        const CallSpec* findFunction (const juce::String& name) const;
        const CallSpec* findAction (const juce::String& name) const;

    private:
        juce::String root;
        std::map<juce::String, CallSpec> components, functions, actions;
    };
}
