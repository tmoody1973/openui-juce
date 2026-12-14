#include "Reconciler.h"
#include "../lang/Schema.h"

#include <cmath>
#include <typeinfo>

namespace openui::render
{
    namespace
    {
        /** A component the registry has no matching definition for (design 6.9): a plain column of
            the children of its component-only props. */
        struct ReconcilerFallback final : RenderedComponent
        {
            void update (const ComponentProps&, const RenderContext&) override {}
        };

        /** One call of setSlotChildren: the slot name the control is told, and the props feeding it.
            A definition has one group per slot; the fallback has one group of all its slots. */
        struct ReconcilerSlotGroup
        {
            juce::String name;
            juce::StringArray props;
        };

        bool reconcilerRendersSame (const juce::var&, const juce::var&, int depth);
        bool reconcilerSamePrimitivesOrValues (const juce::var& a, const juce::var& b)  { return reconcilerRendersSame (a, b, 0); }

        bool reconcilerSameProperties (const juce::NamedValueSet& a, const juce::NamedValueSet& b, int depth)
        {
            // Same keys in the same order, as the reference: a component may iterate an object's keys.
            if (a.size() != b.size())
                return false;

            for (int i = 0; i < a.size(); ++i)
                if (a.getName (i) != b.getName (i) || ! reconcilerRendersSame (a.getValueAt (i), b.getValueAt (i), depth + 1))
                    return false;

            return true;
        }

        /** Two expressions are the same when written the same: a click evaluates the stored Node,
            not `args`, so a new expression must reach the control even when it gives the same value now. */
        bool reconcilerSameNodes (const lang::Node* a, const lang::Node* b)
        {
            if (a == nullptr || b == nullptr)
                return a == b;

            if (a->kind != b->kind || a->name != b->name || a->atCall != b->atCall || a->keys != b->keys
                || a->children.size() != b->children.size() || ! reconcilerSamePrimitivesOrValues (a->value, b->value))
                return false;

            for (size_t i = 0; i < a->children.size(); ++i)
                if (! reconcilerSameNodes (a->children[i].get(), b->children[i].get()))
                    return false;

            return true;
        }

        bool reconcilerSameActions (const lang::ActionValue& a, const lang::ActionValue& b, int depth)
        {
            if (a.steps.size() != b.steps.size())
                return false;

            for (size_t i = 0; i < a.steps.size(); ++i)
            {
                const auto& x = a.steps[i];
                const auto& y = b.steps[i];

                if (x.action != y.action || x.targets != y.targets || x.inert != y.inert
                    || ! reconcilerRendersSame (juce::var (x.args), juce::var (y.args), depth + 1)
                    || ! reconcilerSameNodes (x.value.get(), y.value.get()))
                    return false;
            }

            return true;
        }

        bool reconcilerSameObjects (const juce::var& a, const juce::var& b, int depth)
        {
            if (! a.isObject() || ! b.isObject())
                return false;

            if (a.getObject() == b.getObject())
                return true;

            auto* da = a.getDynamicObject();
            auto* db = b.getDynamicObject();

            if (da == nullptr || db == nullptr)
                return false;

            if (lang::asComponent (a) != nullptr || lang::asComponent (b) != nullptr)
            {
                const auto* ca = lang::asComponent (a);
                const auto* cb = lang::asComponent (b);
                return ca != nullptr && cb != nullptr && ca->type == cb->type && ca->statementId == cb->statementId
                    && ca->name == cb->name && reconcilerSameProperties (ca->getProperties(), cb->getProperties(), depth);
            }

            if (lang::asBinding (a) != nullptr || lang::asBinding (b) != nullptr)
                return lang::asBinding (a) != nullptr && lang::asBinding (b) != nullptr
                    && lang::asBinding (a)->target == lang::asBinding (b)->target;

            if (lang::asAction (a) != nullptr || lang::asAction (b) != nullptr)
                return lang::asAction (a) != nullptr && lang::asAction (b) != nullptr
                    && reconcilerSameActions (*lang::asAction (a), *lang::asAction (b), depth);

            // Any other class compares by identity, as the reference's class instances.
            if (typeid (*da) != typeid (juce::DynamicObject) || typeid (*db) != typeid (juce::DynamicObject))
                return false;

            return reconcilerSameProperties (da->getProperties(), db->getProperties(), depth);
        }

        bool reconcilerSamePrimitives (const juce::var& a, const juce::var& b)
        {
            const auto isNumber = [] (const juce::var& v) { return v.isInt() || v.isInt64() || v.isDouble(); };

            if (isNumber (a) || isNumber (b))
            {
                if (! isNumber (a) || ! isNumber (b))
                    return false;

                const auto x = (double) a, y = (double) b;
                return juce::exactlyEqual (x, y) || (std::isnan (x) && std::isnan (y));   // Object.is: NaN is NaN
            }

            if (a.isString() || b.isString())
                return a.isString() && b.isString() && a.toString() == b.toString();

            if (a.isBool() || b.isBool())
                return a.isBool() && b.isBool() && (bool) a == (bool) b;

            return a.isVoid() == b.isVoid() && a.isUndefined() == b.isUndefined();
        }

        /** The reference's rendersSame (Renderer.tsx:174-215) over juce::var. */
        bool reconcilerRendersSame (const juce::var& a, const juce::var& b, int depth)
        {
            if (depth > 64)   // deeper than any program builds: treat as changed
                return false;

            if (a.isArray() || b.isArray())
            {
                const auto* x = a.getArray();
                const auto* y = b.getArray();

                if (x == nullptr || y == nullptr || x->size() != y->size())
                    return false;

                for (int i = 0; i < x->size(); ++i)
                    if (! reconcilerRendersSame (x->getReference (i), y->getReference (i), depth + 1))
                        return false;

                return true;
            }

            if (a.isObject() || b.isObject())
                return reconcilerSameObjects (a, b, depth);

            return reconcilerSamePrimitives (a, b);
        }

        bool reconcilerSameProps (const ComponentProps& a, const ComponentProps& b)
        {
            return a.bindings == b.bindings && reconcilerRendersSame (a.props, b.props, 0);
        }

        /** The props a control is given: every non-slot prop, each bound one read from the store now. */
        ComponentProps reconcilerResolveProps (const lang::ComponentValue& c, const juce::StringArray& slots, const lang::Store& store)
        {
            ComponentProps out;
            auto* props = new juce::DynamicObject();
            out.props = props;

            for (const auto& p : c.getProperties())
            {
                if (slots.contains (p.name.toString()))
                    continue;

                if (const auto* binding = lang::asBinding (p.value))
                {
                    out.bindings[p.name.toString()] = binding->target;
                    props->setProperty (p.name, store.get (binding->target));
                }
                else
                {
                    props->setProperty (p.name, p.value);
                }
            }

            return out;
        }

        /** The accessible title (design 6.14): the control's own label, else a picture's alt or caption, else a
            TabItem's or AccordionItem's `trigger`, else the enclosing FormControl's label, else its placeholder,
            else its `name` prop (the field's name), else its statement name. */
        juce::String reconcilerTitle (const lang::ComponentValue& c, const juce::var& props, const RenderContext& ctx)
        {
            const auto& label = props["label"];

            if (label.isString() && label.toString().isNotEmpty())
                return label.toString();

            if (label.isInt() || label.isInt64() || label.isDouble())   // a number is a label too: 5 titles "5" (toJsString, not juce's "5.0")
                return lang::toJsString (label);

            // A picture (Image, ImageBlock, ImageText, ImageTextLarge): its alt, else the caption beside it (design 6.4).
            if (props["alt"].isString() && props["alt"].toString().isNotEmpty())
                return props["alt"].toString();

            if (props.hasProperty ("src") && props["title"].isString() && props["title"].toString().isNotEmpty())
                return props["title"].toString();

            if (props["trigger"].isString() && props["trigger"].toString().isNotEmpty())   // ledger 169
                return props["trigger"].toString();

            if (ctx.fieldLabel.isNotEmpty())
                return ctx.fieldLabel;

            if (props["placeholder"].isString() && props["placeholder"].toString().isNotEmpty())
                return props["placeholder"].toString();

            if (props["name"].isString() && props["name"].toString().isNotEmpty())
                return props["name"].toString();

            return c.name;   // last: a statement name means nothing to a listener (m3-rulings.md Ruling 22)
        }

        bool reconcilerInside (const juce::Component* c, const juce::Component* root)
        {
            return c != nullptr && root != nullptr && (c == root || root->isParentOf (c));
        }

        /** Gives focus back to `f` after a pass moved it (design 6.5), only when it was ours, the
            focus has not gone to another window (now null or still inside the root), and `f` can
            still take it. */
        void reconcilerRestoreFocus (juce::Component* f, juce::Component* root)
        {
            auto* now = juce::Component::getCurrentlyFocusedComponent();

            if (reconcilerInside (f, root) && now != f && (now == nullptr || reconcilerInside (now, root))
                && f->getWantsKeyboardFocus() && f->isEnabled() && f->isShowing())
                f->grabKeyboardFocus();
        }
    }

    //==============================================================================
    struct Reconciler::Pass
    {
        const lang::Store& store;
        lang::SchemaContext schema;
        std::map<juce::String, Entry> next;
        std::vector<Entry> graveyard;
        int order = 0;
    };

    Reconciler::Reconciler (const ComponentRegistry& r, juce::var librarySpec)
        : Reconciler (r, librarySpec, ComponentRegistry::unregisteredIn (librarySpec)) {}

    Reconciler::Reconciler (const ComponentRegistry& r, juce::var librarySpec, juce::StringArray unregisteredNames)
        : registry (r), spec (std::move (librarySpec)), unregistered (std::move (unregisteredNames)) {}

    Reconciler::~Reconciler()
    {
        std::vector<Entry> all;

        for (auto& [address, entry] : live)
            all.push_back (std::move (entry));

        live.clear();
        destroy (std::move (all));
    }

    RenderedComponent* Reconciler::reconcile (const lang::Evaluated& evaluated, const lang::Store& store, const RenderContext& ctx)
    {
        warnings.clear();
        ++passCount;
        const juce::Component::SafePointer<juce::Component> focused (juce::Component::getCurrentlyFocusedComponent());

        Pass pass { store, lang::SchemaContext::fromSchema (spec["schema"], unregistered), {}, {}, 0 };
        auto* root = visit (pass, evaluated.root, evaluated.entry.isNotEmpty() ? evaluated.entry : juce::String ("(root)"), ctx);

        for (auto& [address, entry] : live)
            pass.graveyard.push_back (std::move (entry));

        live = std::move (pass.next);
        destroy (std::move (pass.graveyard));

        // Design 6.5: moving a child to a new parent drops its focus (juce_Component.cpp
        // addChildComponent -> removeChildComponent -> giveAwayKeyboardFocusInternal). Give it back.
        reconcilerRestoreFocus (focused.getComponent(), root);

        return root;
    }

    RenderedComponent* Reconciler::visit (Pass& pass, const juce::var& value, const juce::String& address, const RenderContext& ctx)
    {
        const auto* c = lang::asComponent (value);

        if (c == nullptr)
            return nullptr;

        const auto addr = c->name.isNotEmpty() ? c->name : address;

        if (pass.next.count (addr) > 0)
        {
            if (c->name.isEmpty())
                return nullptr;   // mountValue gives unnamed siblings distinct addresses; nothing else can collide

            warnings.push_back ({ "renderer", "duplicate-reference", c->name, c->type, addr,
                                  "\"" + addr + "\" is referenced more than once; only the first reference renders",
                                  "reference each statement once in the tree", true, {} });
            return nullptr;
        }

        const auto* def = registry.find (c->type, spec);
        const auto tag = def != nullptr ? c->type : "(fallback)" + c->type;
        std::vector<ReconcilerSlotGroup> groups;
        juce::StringArray slots;

        if (def != nullptr)
        {
            for (const auto& s : def->slots)
                groups.push_back ({ s, { s } });

            slots = def->slots;
        }
        else
        {
            if (auto* props = spec["schema"]["$defs"][juce::Identifier (c->type)]["properties"].getDynamicObject())
                for (const auto& p : props->getProperties())
                    if (lang::isComponentOnlySlot (p.value, pass.schema))
                        slots.add (p.name.toString());

            groups.push_back ({ "(column)", slots });
        }

        // Claim the address before the children, so the first reference in depth-first order owns it.
        auto& entry = pass.next[addr];
        bool built = false;

        if (auto old = live.find (addr); old != live.end())
        {
            if (old->second.type == tag)
                entry = std::move (old->second);
            else
                pass.graveyard.push_back (std::move (old->second));

            live.erase (old);
        }

        if (entry.control == nullptr)
        {
            entry.type = tag;
            entry.control = def != nullptr && def->create != nullptr ? def->create() : nullptr;

            if (entry.control == nullptr)
                entry.control = std::make_unique<ReconcilerFallback>();

            built = true;
            ++buildCount;
        }

        entry.order = pass.order++;
        auto* control = entry.control.get();
        const bool leavesSlotValues = def != nullptr && (def->slotValuesKeepPositions || def->slotValuesForUpdates);
        auto props = reconcilerResolveProps (*c, leavesSlotValues ? juce::StringArray() : slots, pass.store);
        control->setExplicitFocusOrder (entry.order + 1);   // tab order is the visit order (design 6.14); 0 would mean "none"

        // m3-rulings.md Ruling 24: its own statement is the one whose expression wrote the component (ComponentValue::statementId), not the
        // statement it is reached through: a list in a closed `fields` is closed even under an open `root`, and the reverse.
        auto ownCtx = ctx;
        ownCtx.statementOpen = ctx.runtime != nullptr && ctx.runtime->isStatementOpen (c->statementId);

        const bool contextChanged = entry.seenOpen != ownCtx.statementOpen || entry.seenStreaming != ctx.streaming || entry.seenForm != ctx.formName
                                    || entry.seenValidation != ctx.validation   // m3-rulings.md Ruling 10
                                    || entry.seenCardSlot != ctx.cardSlot;      // m5-rulings.md Ruling 10

        if (built || contextChanged || ! reconcilerSameProps (props, entry.last))
        {
            control->update (props, ownCtx);
            entry.seenOpen = ownCtx.statementOpen;
            entry.seenStreaming = ctx.streaming;
            entry.seenForm = ctx.formName;
            entry.seenValidation = ctx.validation;
            entry.seenCardSlot = ctx.cardSlot;

            if (! built)
                ++updateCount;

            entry.last = std::move (props);
        }

        // After update(): a widget it creates or relabels gets its title in this pass.
        control->setAccessibleTitle (reconcilerTitle (*c, entry.last.props, ctx));

        auto childCtx = ctx;
        control->adjustChildContext (childCtx);

        for (const auto& group : groups)
        {
            std::vector<juce::Component*> children;
            auto slotCtx = childCtx;   // per slot: a card sets cardSlot for this slot only
            control->adjustSlotContext (group.name, slotCtx);

            for (const auto& prop : group.props)
            {
                const auto sources = c->slotSourceIndex.find (prop);
                mountValue (pass, c->getProperty (juce::Identifier (prop)), addr + "/" + prop, slotCtx, children,
                            sources != c->slotSourceIndex.end() ? &sources->second : nullptr,
                            def != nullptr && def->slotValuesKeepPositions);
            }

            // `entry` stays valid: std::map never moves its nodes on insert.
            if (built || entry.mounted[group.name] != children)
            {
                control->setSlotChildren (group.name, children);
                entry.mounted[group.name] = std::move (children);
            }
        }

        return control;
    }

    void Reconciler::mountValue (Pass& pass, const juce::var& value, const juce::String& base, const RenderContext& ctx,
                                 std::vector<juce::Component*>& out, const std::vector<int>* sourceIndexes, bool keepPositions)
    {
        // keepPositions (ComponentDef::slotValuesKeepPositions): one entry per component element at the top level of the list, in
        // written order, a null where visit refused it (a second reference to a named statement); nested lists are not
        // flattened and are no components. The owner can then line its k-th entry up with its k-th component element.
        //
        // One address for both branches: the written index (m3-rulings.md Ruling 9), then the two-unnamed-siblings rule.
        const auto addressOf = [&] (const lang::ComponentValue* c, int index, int position)
        {
            auto address = base + "/" + juce::String (index);

            if (c != nullptr && c->name.isEmpty() && pass.next.count (address) > 0)
                address << "~" << position;   // two unnamed siblings at one index (`@Each([0, 0], "x", a[x])`): both render

            return address;
        };

        if (keepPositions)
        {
            if (const auto* items = value.getArray())
            {
                for (int i = 0; i < items->size(); ++i)
                {
                    const auto* c = lang::asComponent (items->getReference (i));

                    if (c == nullptr)
                        continue;

                    out.push_back (visit (pass, items->getReference (i), addressOf (c, c->sourceIndex >= 0 ? c->sourceIndex : i, i), ctx));
                }
            }
            else if (lang::asComponent (value) != nullptr)
            {
                out.push_back (visit (pass, value, base, ctx));
            }

            return;
        }

        if (const auto* items = value.getArray())
        {
            for (int i = 0; i < items->size(); ++i)
            {
                const auto& item = items->getReference (i);
                const auto* c = lang::asComponent (item);

                // m3-rulings.md Ruling 9: the owner's record of the written index, else the item's own, else its position.
                const auto index = sourceIndexes != nullptr && (size_t) i < sourceIndexes->size() ? (*sourceIndexes)[(size_t) i]
                                 : c != nullptr && c->sourceIndex >= 0 ? c->sourceIndex : i;
                const auto address = addressOf (c, index, i);

                if (item.isArray())
                    mountValue (pass, item, address, ctx, out, nullptr);
                else if (auto* child = visit (pass, item, address, ctx))
                    out.push_back (child);
            }
        }
        else if (auto* child = visit (pass, value, base, ctx))
        {
            out.push_back (child);   // a single-component slot: no index segment
        }
        else if (auto* object = value.getDynamicObject(); object != nullptr && typeid (*object) == typeid (juce::DynamicObject))   // plain literals only, as reconcilerSameValues
        {
            // An object literal slot value (CompositeCardItem's footer: {price, button}): its components mount in written order,
            // each at the object's address plus its key (m5-rulings-cards.md Ruling 10).
            for (const auto& property : object->getProperties())
                mountValue (pass, property.value, base + "/" + property.name.toString(), ctx, out, nullptr);
        }
    }

    void Reconciler::destroy (std::vector<Entry> dead)
    {
        // Reverse pre-order of the pass that last reached them: children before parents.
        std::sort (dead.begin(), dead.end(), [] (const Entry& a, const Entry& b) { return a.order > b.order; });

        for (auto& e : dead)
        {
            if (auto* parent = e.control->getParentComponent())
                parent->removeChildComponent (e.control.get());

            e.control.reset();
        }
    }

    RenderedComponent* Reconciler::find (const juce::String& address) const
    {
        const auto it = live.find (address);
        return it != live.end() ? it->second.control.get() : nullptr;
    }

    juce::String Reconciler::typeOf (const juce::String& address) const
    {
        const auto it = live.find (address);
        return it != live.end() ? it->second.type : juce::String();
    }

    juce::StringArray Reconciler::addresses() const
    {
        juce::StringArray out;

        for (const auto& [address, entry] : live)
            out.add (address);

        return out;   // std::map order: already sorted
    }
}
