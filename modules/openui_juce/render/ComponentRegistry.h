#pragma once

#include "RenderedComponent.h"

#include <functional>
#include <memory>
#include <vector>

namespace openui::render
{
    /** One component: its props schema (the shape of its entry under `schema.$defs` in a LibrarySpec),
        the text the system prompt shows for it, which props are slots, and a factory.

        `create` must be pure: it returns a new, unparented component and touches nothing else
        (no globals, no I/O, no registry or Runtime access), because the reconciler may call it at
        any re-parse and expects a fresh instance each time. */
    struct ComponentDef
    {
        // Member order is part of the contract: `ComponentDef { name, schema, description, slots, create }`.
        juce::String name;
        juce::var propsSchema;
        juce::String description;

        /** Props that are mounted as child components (design 6.3). Every other prop is data. */
        juce::StringArray slots;

        std::function<std::unique_ptr<RenderedComponent>()> create;

        /** Props the signature prints as `$binding<T>`. Left empty, a component whose schema is
            exactly a standard one takes its bindable props from the vendored signature. */
        juce::StringArray bindable {};   // default initialiser: a five-member initializer must not warn

        /** Keeps the slot's list positions. When true the reconciler also leaves each slot prop's raw value (plain values AND
            component values, in written order) in `ComponentProps::props`, besides mounting its components through
            setSlotChildren. A slot's children arrive without the plain values between them, so a component that must tell
            which list position each child belongs to (Table's `Col.data`) reads the list here. The slot is mounted
            differently from the ordinary way (and from `slotValuesForUpdates`): one entry per top-level component element in
            written order, null where the reconciler refused one (a second reference to a named statement), nested lists
            neither flattened nor mounted; so the k-th entry is always the k-th component element. Off by default: a
            component that sets it is told again whenever any value in the list changes. */
        bool slotValuesKeepPositions = false;
        /** Wants update() when anything inside a slot changes. When true the reconciler also leaves each slot prop's raw
            value in `ComponentProps::props`, so update() is called whenever anything inside a slot changes. Unlike
            `slotValuesKeepPositions` the slot is mounted as usual (nested lists flattened, m3-rulings.md Ruling 9
            addresses), so the children do not line up with the list positions. TabItem and Carousel read it to see their
            content grow while a reply streams. */
        bool slotValuesForUpdates = false;
    };

    /** The set of components a Panel can render, and the source of the LibrarySpec the system
        prompt is built from (R11, R12). Everything it holds is pure data and pure factories: a
        registry has no state besides its definitions, so one may be shared and read from any thread
        once built. Host functions given to components (getValue, showError) are the same: pure,
        message thread only.

        Build it before the first Panel that uses it, and keep it alive longer than every such Panel: a Panel reads
        `librarySpec()` once, when it is constructed, so a component added later is not seen by it. A guide with a
        worked example: docs/custom-components.md. */
    class ComponentRegistry
    {
    public:
        /** Adds a component. Never throws; a duplicate name replaces the earlier definition
            (and keeps its place in the order). */
        void add (ComponentDef);

        /** The whole LibrarySpec: `root`, `components` (a generated `signature` and the
            `description` of each), and `schema` with `properties` naming every component and `$defs`
            holding their schemas, `ActionExpression`, and any other `$defs` entry a schema refers
            to, copied from the vendored library. */
        juce::var librarySpec (const juce::String& root = "Stack") const;

        /** Standard components `librarySpec` carries in `$defs` without listing them in `properties`: ones a schema refers to
            that nobody registered. A slot that lists one is still a component-only slot (spec 8.4), so the Panel and Reconciler
            hand this to the lang layer directly. Read off the spec it is given, so a host-supplied spec gets its own list.
            It is never written into the spec, which is what gets exported as `openui-spec.json`. */
        static juce::StringArray unregisteredIn (const juce::var& librarySpec);

        /** `unregisteredIn (librarySpec())`. */
        juce::StringArray unregisteredComponents() const  { return unregisteredIn (librarySpec()); }

        /** The definition for `name`, only when `librarySpec`'s `schema.$defs[name]` is JSON-equal
            to the schema it was registered with (same keys in the same order, same values).
            Otherwise a component of that name is not the one the factory was written for. */
        const ComponentDef* find (const juce::String& name, const juce::var& librarySpec) const;

        /** The `$defs` entry of a standard component from the embedded vendored library
            (vendor/openui-react-ui-0.20.3), as a copy; void for an unknown name. */
        static juce::var standardSchema (const juce::String& name);

        /** The `description` of a standard component in the vendored library (what the system prompt
            shows for it); empty for an unknown name. Registering a standard component with this text
            and `standardSchema` keeps `find()` and the signature identical to the vendored ones. */
        static juce::String standardDescription (const juce::String& name);

    private:
        std::vector<ComponentDef> defs;
    };
}
