#include "RackOrder.h"

#include <openui_juce/openui_juce.h>

#include <algorithm>
#include <vector>

namespace sixteen
{
    namespace
    {
        using openui::lang::Token;
        using openui::lang::TokenType;

        bool opens (TokenType t)  { return t == TokenType::LParen || t == TokenType::LBracket || t == TokenType::LBrace; }
        bool closes (TokenType t) { return t == TokenType::RParen || t == TokenType::RBracket || t == TokenType::RBrace; }

        /** The tokens of `root`'s statement: from `root` to the newline at bracket depth zero (or the end). */
        std::pair<size_t, size_t> rootStatement (const std::vector<Token>& tokens)
        {
            for (size_t i = 0; i + 1 < tokens.size(); ++i)
            {
                const auto lineStart = i == 0 || tokens[i - 1].type == TokenType::Newline;

                if (! lineStart || tokens[i].type != TokenType::Identifier || tokens[i].text != "root" || tokens[i + 1].type != TokenType::Assign)
                    continue;

                int depth = 0;
                auto end = i;

                for (; end < tokens.size() && tokens[end].type != TokenType::End; ++end)
                {
                    if (opens (tokens[end].type))  ++depth;
                    if (closes (tokens[end].type)) --depth;
                    if (depth <= 0 && tokens[end].type == TokenType::Newline)
                        break;
                }

                return { i, end };
            }

            return { 0, 0 };
        }
    }

    juce::String rackOrderPatch (const juce::String& program, const std::function<int (const juce::String&)>& positionOf)
    {
        const auto tokens = openui::lang::lex (program);
        const auto [first, last] = rootStatement (tokens);

        // root = Component([ ... ] ...
        if (last < first + 6 || tokens[first + 2].type != TokenType::ComponentName || tokens[first + 3].type != TokenType::LParen
            || tokens[first + 4].type != TokenType::LBracket)
            return {};

        struct Child { size_t token; int position; };
        std::vector<Child> devices;   // the children that are a bare reference to a Device, in list order
        int depth = 0, inElement = 0;   // the element's tokens so far, newlines aside (a list may span lines)
        auto lastToken = first + 5;

        for (auto i = first + 5; i < last && depth >= 0; ++i)
        {
            const auto t = tokens[i].type;

            if (depth == 0 && (t == TokenType::Comma || t == TokenType::RBracket))
            {
                if (inElement == 1 && tokens[lastToken].type == TokenType::Identifier)
                    if (const auto at = positionOf (tokens[lastToken].text); at > 0)
                        devices.push_back ({ lastToken, at });

                inElement = 0;
            }
            else if (t != TokenType::Newline)
            {
                ++inElement;
                lastToken = i;
            }

            if (opens (t))  ++depth;
            if (closes (t)) --depth;   // the list's own `]` takes it below zero: done
        }

        auto sorted = devices;
        std::stable_sort (sorted.begin(), sorted.end(), [] (const Child& a, const Child& b) { return a.position < b.position; });

        if (std::equal (devices.begin(), devices.end(), sorted.begin(), [] (const Child& a, const Child& b) { return a.token == b.token; }))
            return {};

        const auto from = tokens[first].begin;
        auto statement = program.substring (from, tokens[last - 1].end);

        for (auto k = devices.size(); k-- > 0;)   // back to front, so earlier offsets still hold
            statement = statement.replaceSection (tokens[devices[k].token].begin - from,
                                                  tokens[devices[k].token].end - tokens[devices[k].token].begin,
                                                  tokens[sorted[k].token].text);

        return statement + "\n";
    }
}
