#include "Reach.h"

#include <algorithm>
#include <deque>
#include <map>

namespace openui::lang
{
    void walkReferences (const Node& root, const std::function<void (const Node&)>& fn)
    {
        struct Scope { juce::String name; const Scope* outer; };
        std::deque<Scope> scopes;   // stable addresses
        std::vector<std::pair<const Node*, const Scope*>> todo { { &root, nullptr } };

        while (! todo.empty())
        {
            const auto [node, scope] = todo.back();
            todo.pop_back();

            if (node->kind == Node::Kind::Ref)
            {
                auto* s = scope;

                while (s != nullptr && s->name != node->name)
                    s = s->outer;

                if (s == nullptr)
                    fn (*node);
            }

            const Scope* inner = scope;

            if (const auto loopName = node->eachVariable(); loopName.isNotEmpty())
                inner = &scopes.emplace_back (Scope { loopName, scope });

            for (auto i = node->children.size(); i-- > 0;)
                todo.emplace_back (node->children[i].get(), i == 2 ? inner : scope);
        }
    }

    std::set<juce::String> reachableFrom (const ProgramSnapshot& snapshot, const juce::String& entry)
    {
        std::map<juce::String, const Statement*> byName;

        for (const auto* s : snapshot.statements)
            byName[s->name] = s;

        std::set<juce::String> reached;
        std::vector<const Statement*> todo;   // iterative: reference chains can be long

        const auto reach = [&] (const juce::String& name)
        {
            if (! reached.insert (name).second)
                return;

            if (const auto it = byName.find (name); it != byName.end())
                todo.push_back (it->second);
        };

        if (byName.count (entry) != 0)
            reach (entry);

        for (const auto* s : snapshot.statements)
            if (s->kind != Statement::Kind::Value)
                reach (s->name);

        while (! todo.empty())
        {
            const auto* s = todo.back();
            todo.pop_back();
            walkReferences (*s->value, [&] (const Node& n) { reach (n.name); });
        }

        return reached;
    }

    std::map<juce::String, juce::StringArray> queriesRead (const ProgramSnapshot& snapshot)
    {
        std::map<juce::String, const Statement*> byName;

        for (const auto* s : snapshot.statements)
            byName[s->name] = s;

        std::map<juce::String, juce::StringArray> reads;

        for (const auto* request : snapshot.statements)
        {
            if (request->kind != Statement::Kind::Query && request->kind != Statement::Kind::Mutation)
                continue;

            auto& found = reads[request->name];
            std::set<juce::String> visited;
            std::vector<const Node*> todo;   // iterative: reference chains can be long
            const auto& args = request->value->children;

            for (size_t i = std::min<size_t> (2, args.size()); i-- > 0;)   // tool, args; not defaults or refresh
                todo.push_back (args[i].get());

            while (! todo.empty())
            {
                const auto* node = todo.back();
                todo.pop_back();

                walkReferences (*node, [&] (const Node& ref)
                {
                    const auto it = byName.find (ref.name);

                    if (it == byName.end() || ! visited.insert (ref.name).second)
                        return;

                    if (it->second->kind == Statement::Kind::Query)
                        found.add (ref.name);
                    else if (it->second->kind == Statement::Kind::Value)
                        todo.push_back (it->second->value.get());
                });
            }
        }

        return reads;
    }

    std::set<juce::String> queriesInCycles (const std::map<juce::String, juce::StringArray>& reads)
    {
        std::set<juce::String> cyclic;

        // ponytail: one search per query, O(n * edges); programs hold a handful of queries
        for (const auto& [start, direct] : reads)
        {
            std::set<juce::String> seen;
            std::vector<juce::String> todo (direct.begin(), direct.end());

            while (! todo.empty())
            {
                const auto name = todo.back();
                todo.pop_back();

                if (name == start)
                {
                    cyclic.insert (start);
                    break;
                }

                if (! seen.insert (name).second)
                    continue;

                if (const auto it = reads.find (name); it != reads.end())
                    todo.insert (todo.end(), it->second.begin(), it->second.end());
            }
        }

        return cyclic;
    }
}
