#pragma once

#include "../render/ComponentRegistry.h"

namespace openui::render
{
    /** Registers the standard components that have a native control. Milestone 3 builds them in
        groups; each group is added here by a later task. Every component is registered with its
        schema and description from the vendored library (`standardComponent`), so
        `ComponentRegistry::find` matches the library a Panel is given by default. */
    void registerStandardComponents (ComponentRegistry&);

    /** The groups registerStandardComponents calls. */
    void registerLayoutComponents (ComponentRegistry&);   // Stack, Separator
    void registerTextComponents (ComponentRegistry&);     // TextContent, Label, InlineHeader, CardHeader
    void registerButtonComponents (ComponentRegistry&);   // Icon, Button, Buttons, IconButton
    void registerFormComponents (ComponentRegistry&);     // Form, FormControl
    void registerTextFieldComponents (ComponentRegistry&); // Input, TextArea, Select, SelectItem
    void registerChoiceComponents (ComponentRegistry&);    // CheckBoxGroup, RadioGroup, SwitchGroup and their items
    void registerChoiceCardComponents (ComponentRegistry&); // Chips, OptionCards and their items (called by registerChoiceComponents)
    void registerSliderComponents (ComponentRegistry&);    // Slider

    /** A form field as the FormControl around it sees it (design 6.8): its error ("" for none) and
        whether its rules make it required (the label's asterisk). */
    struct FormFieldStatus
    {
        virtual ~FormFieldStatus() = default;
        virtual juce::String fieldError() const = 0;
        virtual bool fieldRequired() const = 0;
    };

    /** A FormControl: told when the field inside it changes its error or required flag. The field
        finds it with findParentComponentOfClass; the FormControl also reads the field when mounted. */
    struct FormFieldObserver
    {
        virtual ~FormFieldObserver() = default;
        virtual void fieldStatusChanged() = 0;
    };

    /** A standard component's definition: schema and description straight from the vendored library. */
    inline ComponentDef standardComponent (const juce::String& name, juce::StringArray slots,
                                           std::function<std::unique_ptr<RenderedComponent>()> create)
    {
        return { name, ComponentRegistry::standardSchema (name), ComponentRegistry::standardDescription (name),
                 std::move (slots), std::move (create) };
    }
}
