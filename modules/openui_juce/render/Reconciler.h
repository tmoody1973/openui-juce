#pragma once

#include "ComponentRegistry.h"
#include "../lang/Diagnostics.h"
#include "../lang/Evaluator.h"
#include "../lang/Store.h"

#include <map>
#include <memory>
#include <vector>

namespace openui::render
{
    /** Maps each evaluated tree onto live controls, one per address (design 6.4, 6.5; R10).

        Address: a component that is a statement's whole value has that statement's name, wherever
        it is referenced. Any other has `parent/slot/index`: the index is the element's source index
        in the list literal when it has one (`ComponentValue::sourceIndex`), else its evaluated
        position (`@Each` items). A slot that holds one component, not a list, adds no index
        (`f/fields/0/input`). A list literal written as a slot records each kept item's written
        index on its owner (`ComponentValue::slotSourceIndex`, m3-rulings.md Ruling 9); that index wins, so a
        nested list (`Stack([header, rows])`, `Stack([header, @Each(...)])`) holds still while a
        forward reference arrives. Items inside a nested list use their own source index, else
        their position. Two unnamed siblings that would share an address get `~<position>`
        appended, so both render. The root, when unnamed, is the entry statement's name.

        Per pass: same address and type with props that render the same, nothing is called; props
        that differ, `update`; a different type, a new control. Every address not reached is
        destroyed after the walk, children before parents, each detached from its parent first. A
        second reference to a named statement renders nothing and adds a "renderer" warning.

        A control's props are compared and passed with each bound prop replaced by the store's
        current value. Slot props are not passed as props; their children are given to the control
        with `setSlotChildren`, only when that slot's list of controls changed (or the control is new).

        Message thread only. */
    class Reconciler
    {
    public:
        /** `registry` must outlive the reconciler. `librarySpec` is the spec the program was
            evaluated against; a component without a matching definition renders as a column of
            its component-only props' children (design 6.9). */
        Reconciler (const ComponentRegistry&, juce::var librarySpec);

        /** The same, with the spec's unregistered standard components already worked out (`ComponentRegistry::unregisteredIn`). */
        Reconciler (const ComponentRegistry&, juce::var librarySpec, juce::StringArray unregistered);
        ~Reconciler();

        /** One pass. Returns the root control (owned here), or null when nothing renders. The
            caller parents the root; the reconciler detaches it before destroying it. Keyboard
            focus on a control that is moved to a new parent is given back after the move, only
            when focus is now null or still inside the root (another window keeps what it took)
            and the control still wants focus and is enabled. A root whose type changed cannot
            get focus back here: the new root is not parented yet, so it is not showing. The
            Panel (Task 6) restores focus after it parents the new root. */
        RenderedComponent* reconcile (const lang::Evaluated&, const lang::Store&, const RenderContext&);

        RenderedComponent* find (const juce::String& address) const;

        /** The type tag at `address` (a component name, or "(fallback)<Name>"); empty if none. */
        juce::String typeOf (const juce::String& address) const;

        /** Every live address, sorted. */
        juce::StringArray addresses() const;

        /** Counters since construction, for tests. builds(): controls created; a new control's
            first `update` is part of its build and is NOT counted as an update. updates(): calls
            of `update` on an existing control whose props changed. */
        int builds() const  { return buildCount; }
        int updates() const  { return updateCount; }

        /** Passes run since construction (a coalescing test counts them). */
        int passes() const  { return passCount; }

        /** The last pass's warnings: one `duplicate-reference` per extra reference to a statement. */
        const std::vector<lang::Diagnostic>& diagnostics() const  { return warnings; }

    private:
        struct Entry
        {
            juce::String type;   // the component's name, or "(fallback)<Name>"
            std::unique_ptr<RenderedComponent> control;
            ComponentProps last;
            bool seenOpen = false;        // likewise, whether its own statement was open
            bool seenStreaming = false;   // the context it was last updated with: a change calls update once
            juce::String seenForm;
            FormValidation* seenValidation = nullptr;
            CardSlot seenCardSlot = CardSlot::none;
            std::map<juce::String, std::vector<juce::Component*>> mounted;   // slot -> what it was last given
            int order = 0;       // pre-order position in the pass that last reached it
        };

        struct Pass;

        RenderedComponent* visit (Pass&, const juce::var& value, const juce::String& address, const RenderContext&);
        void mountValue (Pass&, const juce::var& slotValue, const juce::String& base, const RenderContext&,
                         std::vector<juce::Component*>& out, const std::vector<int>* sourceIndexes, bool keepPositions = false);
        void destroy (std::vector<Entry>);

        const ComponentRegistry& registry;
        juce::var spec;
        juce::StringArray unregistered;   // the registry's unregistered standard components, taken at construction
        std::map<juce::String, Entry> live;
        std::vector<lang::Diagnostic> warnings;
        int buildCount = 0, updateCount = 0, passCount = 0;

        JUCE_DECLARE_NON_COPYABLE (Reconciler)
    };
}
