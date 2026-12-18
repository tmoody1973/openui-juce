#include "Store.h"
#include "Text.h"

#include <algorithm>
#include <cmath>

namespace openui::lang
{
    namespace
    {
        bool storeIsNumber (const juce::var& v)  { return v.isInt() || v.isInt64() || v.isDouble(); }

        /** True when a write of `b` over `a` changes nothing. As compactJson, except JSON writes NaN and
            both infinities as null: a number equals only a number (NaN equals NaN, so a write-back of
            NaN still ends), at any depth. */
        bool storeSameValue (const juce::var& a, const juce::var& b)
        {
            if (storeIsNumber (a) || storeIsNumber (b))
            {
                const auto x = (double) a, y = (double) b;
                return storeIsNumber (a) && storeIsNumber (b) && ((std::isnan (x) && std::isnan (y)) || juce::exactlyEqual (x, y));
            }

            if (const auto *p = a.getArray(), *q = b.getArray(); p != nullptr || q != nullptr)
                return p != nullptr && q != nullptr && p->size() == q->size()
                    && std::equal (p->begin(), p->end(), q->begin(), storeSameValue);

            if (auto *o = a.getDynamicObject(), *r = b.getDynamicObject(); o != nullptr && r != nullptr)
            {
                const auto& ps = o->getProperties();
                const auto& qs = r->getProperties();

                for (int i = 0; i < ps.size(); ++i)
                    if (i >= qs.size() || ps.getName (i) != qs.getName (i) || ! storeSameValue (ps.getValueAt (i), qs.getValueAt (i)))
                        return false;

                return ps.size() == qs.size();
            }

            return compactJson (a) == compactJson (b);
        }
    }

    void Store::write (const juce::String& name, const juce::var& value)
    {
        vars.set (juce::Identifier (name), value);   // NamedValueSet keeps insertion order
    }

    void Store::applyDefaults (const juce::var& defaults)
    {
        if (auto* obj = defaults.getDynamicObject())
            for (const auto& p : obj->getProperties())
                if (touched.count (p.name.toString()) == 0 && hostOwned.count (p.name.toString()) == 0)
                    write (p.name.toString(), p.value);
    }

    void Store::applyPersisted (const juce::var& saved)
    {
        if (auto* obj = saved.getDynamicObject())
            for (const auto& p : obj->getProperties())
                set (p.name.toString(), p.value);
    }

    juce::var Store::get (const juce::String& name) const
    {
        if (auto* v = vars.getVarPointer (juce::Identifier (name)))
            return *v;

        return {};
    }

    bool Store::set (const juce::String& name, const juce::var& value)
    {
        touched.insert (name);

        if (const auto* old = vars.getVarPointer (juce::Identifier (name)); old != nullptr && storeSameValue (*old, value))
            return false;

        write (name, value);
        return true;
    }

    bool Store::reset (const juce::String& name, const juce::var& declaredDefault)
    {
        touched.erase (name);
        const auto* old = vars.getVarPointer (juce::Identifier (name));
        const bool changed = old == nullptr || ! storeSameValue (*old, declaredDefault);
        write (name, declaredDefault);
        return changed;
    }

    juce::var Store::values() const
    {
        auto* out = new juce::DynamicObject();

        for (const auto& p : vars)
            out->setProperty (p.name, p.value);

        return juce::var (out);
    }

    bool Store::setField (const juce::String& form, const juce::String& field,
                          const juce::String& componentType, const juce::var& value)
    {
        for (auto& f : fields)
            if (f.form == form && f.name == field)
            {
                const bool changed = f.componentType != componentType || ! storeSameValue (f.value, value);
                f.componentType = componentType;
                f.value = value;
                f.boundVar = {};
                return changed;
            }

        fields.push_back ({ form, field, componentType, value, {} });
        return true;
    }

    void Store::bindField (const juce::String& form, const juce::String& field,
                           const juce::String& componentType, const juce::String& var)
    {
        if (form.isEmpty())
            return;

        for (auto& f : fields)
            if (f.form == form && f.name == field)
            {
                f.componentType = componentType;
                f.boundVar = var;
                return;
            }

        fields.push_back ({ form, field, componentType, {}, var });
    }

    juce::var Store::formState (const juce::String& form) const
    {
        auto* outObj = new juce::DynamicObject();
        const juce::var out (outObj);   // owns outObj
        auto* scope = outObj;

        if (form.isNotEmpty())
        {
            scope = new juce::DynamicObject();
            outObj->setProperty (juce::Identifier (form), juce::var (scope));
        }
        else
        {
            for (const auto& p : vars)
                outObj->setProperty (p.name, p.value);
        }

        for (const auto& f : fields)
        {
            if (f.form != form)
                continue;

            auto* entry = new juce::DynamicObject();
            entry->setProperty ("value", f.boundVar.isNotEmpty() ? get (f.boundVar) : f.value);
            entry->setProperty ("componentType", f.componentType);
            scope->setProperty (juce::Identifier (f.name), juce::var (entry));
        }

        // A named form with no fields reports nothing, not an empty shell.
        if (form.isNotEmpty() && scope->getProperties().size() == 0)
            return juce::var (new juce::DynamicObject());

        return out;
    }
}
