#include "Parser.h"
#include "Lexer.h"
#include "Text.h"

#include <algorithm>

// The expression parser is a port of @openuidev/lang-core expressions.ts (a Pratt parser; MIT,
// see spec/LICENSE.upstream). Like the reference it is lenient: a missing closer is implied and
// an unexpected token reads as null, so a truncated or sloppy statement still parses.
namespace openui::lang
{
    namespace
    {
        enum Precedence { none = 0, ternary, logicalOr, logicalAnd, equality, comparison, additive, multiplicative, unary, member };

        /** Built-ins, steps and Action: an uppercase call to one of these needs `@`, except Action. */
        bool isBuiltinName (const juce::String& name)
        {
            static const juce::StringArray names { "Count", "First", "Last", "Sum", "Avg", "Min", "Max", "Filter", "Sort",
                                                   "Round", "Abs", "Floor", "Ceil", "Each", "Set", "Reset", "Run",
                                                   "ToAssistant", "OpenUrl", "Action" };
            return names.contains (name);
        }

        struct DepthExceeded {};

        std::unique_ptr<Node> makeNode (Node::Kind kind, juce::String name = {})
        {
            auto node = std::make_unique<Node>();
            node->kind = kind;
            node->name = std::move (name);
            return node;
        }

        std::unique_ptr<Node> literal (juce::var value)
        {
            auto node = makeNode (Node::Kind::Literal);
            node->value = std::move (value);
            return node;
        }

        class ExpressionParser
        {
        public:
            explicit ExpressionParser (std::vector<Token> t) : tokens (std::move (t)) {}

            std::unique_ptr<Node> parse (int minPrecedence = none)
            {
                if (++depth > maxNestingDepth)
                    throw DepthExceeded{};

                auto left = parsePrefix();
                int chain = 0;   // a left-associative chain deepens the tree once per step

                while (infixPrecedence (current()) > minPrecedence)
                {
                    if (++depth > maxNestingDepth)
                        throw DepthExceeded{};

                    ++chain;
                    left = parseInfix (std::move (left));
                }

                depth -= chain + 1;
                return left;
            }

            bool atEnd() const  { return current().type == TokenType::End; }

        private:
            const Token& current() const  { return tokens[std::min (pos, tokens.size() - 1)]; }
            const Token& peek() const     { return tokens[std::min (pos + 1, tokens.size() - 1)]; }
            const Token& advance()        { const auto& t = current(); pos = std::min (pos + 1, tokens.size() - 1); return t; }

            bool is (TokenType type) const                     { return current().type == type; }
            bool isOp (const char* op) const                   { return is (TokenType::Op) && current().text == op; }
            void skip (TokenType type)                         { if (is (type)) advance(); }

            static int infixPrecedence (const Token& t)
            {
                if (t.type == TokenType::Question)                               return ternary;
                if (t.type == TokenType::Dot || t.type == TokenType::LBracket)    return member;
                if (t.type != TokenType::Op)                                      return none;
                if (t.text == "||")                                               return logicalOr;
                if (t.text == "&&")                                               return logicalAnd;
                if (t.text == "==" || t.text == "!=")                             return equality;
                if (t.text == ">" || t.text == "<" || t.text == ">=" || t.text == "<=") return comparison;
                if (t.text == "+" || t.text == "-")                               return additive;
                if (t.text == "*" || t.text == "/" || t.text == "%")              return multiplicative;
                return none;
            }

            /** A key or field: names, strings, numbers, component names, $names ($ dropped); else "?". */
            juce::String readKey()
            {
                const auto t = advance();

                if (t.type == TokenType::Identifier || t.type == TokenType::ComponentName)  return t.text;
                if (t.type == TokenType::String)                                            return t.value.toString();
                if (t.type == TokenType::Number)    return t.value.isVoid() ? t.text : jsNumberToString ((double) t.value);
                if (t.type == TokenType::StateName)                                         return t.text.substring (1);
                return "?";
            }

            std::unique_ptr<Node> parsePrefix()
            {
                const auto& t = current();
                using T = TokenType;

                if (t.type == T::String || t.type == T::Number || t.type == T::True || t.type == T::False || t.type == T::Null)
                    return literal (advance().value);

                if (t.type == T::LBracket)
                {
                    auto node = makeNode (Node::Kind::Array);
                    advance();
                    parseList (node->children, T::RBracket);
                    return node;
                }

                if (t.type == T::LBrace)
                    return parseObject();

                if (t.type == T::StateName)
                {
                    const auto name = advance().text;

                    if (! is (T::Assign))
                        return makeNode (Node::Kind::StateRef, name);

                    advance();
                    auto node = makeNode (Node::Kind::Assign, name);
                    node->children.push_back (parse());
                    return node;
                }

                if (t.type == T::ComponentName && peek().type == T::LParen && (! isBuiltinName (t.text) || t.text == "Action"))
                    return parseCall (false);

                if (t.type == T::FunctionName && peek().type == T::LParen)
                    return parseCall (true);

                if (t.type == T::ComponentName || t.type == T::FunctionName || t.type == T::Identifier)
                    return makeNode (Node::Kind::Ref, advance().text);

                if (t.type == T::Op && (t.text == "!" || t.text == "-"))
                {
                    auto node = makeNode (Node::Kind::Unary, advance().text);
                    node->children.push_back (parse (unary));
                    return node;
                }

                if (t.type == T::LParen)
                {
                    advance();
                    auto inner = parse();
                    skip (T::RParen);
                    return inner;
                }

                advance();   // unexpected token: skipped, reads as null (as the reference does)
                return literal ({});
            }

            std::unique_ptr<Node> parseInfix (std::unique_ptr<Node> left)
            {
                const auto t = advance();

                if (t.type == TokenType::Question)
                {
                    auto node = makeNode (Node::Kind::Ternary);
                    node->children.push_back (std::move (left));
                    node->children.push_back (parse());
                    skip (TokenType::Colon);
                    node->children.push_back (parse());
                    return node;
                }

                if (t.type == TokenType::Dot)
                {
                    auto node = makeNode (Node::Kind::Member, readKey());
                    node->children.push_back (std::move (left));
                    return node;
                }

                if (t.type == TokenType::LBracket)
                {
                    auto node = makeNode (Node::Kind::Index);
                    node->children.push_back (std::move (left));
                    node->children.push_back (parse());
                    skip (TokenType::RBracket);
                    return node;
                }

                auto node = makeNode (Node::Kind::Binary, t.text);
                node->children.push_back (std::move (left));
                node->children.push_back (parse (infixPrecedence (t)));
                return node;
            }

            /** Elements up to `closer`; commas are optional and trailing commas ignored. */
            void parseList (std::vector<std::unique_ptr<Node>>& into, TokenType closer)
            {
                while (! is (closer) && ! atEnd())
                {
                    if (is (TokenType::Comma))
                    {
                        advance();
                        continue;
                    }

                    into.push_back (parse());
                }

                skip (closer);
            }

            std::unique_ptr<Node> parseCall (bool atCall)
            {
                auto node = makeNode (Node::Kind::Call, advance().text);
                node->atCall = atCall;
                advance();   // (
                parseList (node->children, TokenType::RParen);
                return node;
            }

            std::unique_ptr<Node> parseObject()
            {
                auto node = makeNode (Node::Kind::Object);
                advance();   // {

                while (! is (TokenType::RBrace) && ! atEnd())
                {
                    if (is (TokenType::Comma))
                    {
                        advance();
                        continue;
                    }

                    node->keys.add (readKey());
                    skip (TokenType::Colon);
                    node->children.push_back (parse());
                }

                skip (TokenType::RBrace);
                return node;
            }

            std::vector<Token> tokens;
            size_t pos = 0;
            int depth = 0;
        };

        Statement::Kind classify (const Token& nameToken, const Node& value)
        {
            if (value.kind == Node::Kind::Call && value.name == "Query")     return Statement::Kind::Query;
            if (value.kind == Node::Kind::Call && value.name == "Mutation")  return Statement::Kind::Mutation;
            if (nameToken.type == TokenType::StateName)                       return Statement::Kind::State;
            return Statement::Kind::Value;
        }

        juce::String joinChildren (const Node& node, const char* separator)
        {
            juce::StringArray parts;

            for (const auto& child : node.children)
                parts.add (child->toDebugString());

            return parts.joinIntoString (separator);
        }
    }

    //==============================================================================
    juce::String Node::toDebugString() const
    {
        switch (kind)
        {
            case Kind::Literal:
                if (value.isString())  return "\"" + value.toString() + "\"";
                if (value.isBool())    return (bool) value ? "true" : "false";
                if (value.isVoid())    return "null";
                if (value.isObject() || value.isArray())   // a captured loop variable (cloneWith)
                    return juce::JSON::toString (value, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none));
                return jsNumberToString ((double) value);

            case Kind::Array:     return "[" + joinChildren (*this, " ") + "]";
            case Kind::Call:      return "(" + juce::String (atCall ? "@" : "") + name + (children.empty() ? "" : " " + joinChildren (*this, " ")) + ")";
            case Kind::Ref:
            case Kind::StateRef:  return name;
            case Kind::Member:    return "(. " + children[0]->toDebugString() + " " + name + ")";
            case Kind::Index:     return "([] " + joinChildren (*this, " ") + ")";
            case Kind::Unary:
            case Kind::Binary:    return "(" + name + " " + joinChildren (*this, " ") + ")";
            case Kind::Ternary:   return "(? " + joinChildren (*this, " ") + ")";
            case Kind::Assign:    return "(= " + name + " " + children[0]->toDebugString() + ")";
            case Kind::Object:
            {
                juce::StringArray parts;

                for (size_t i = 0; i < children.size(); ++i)
                    parts.add (keys[(int) i] + ": " + children[i]->toDebugString());

                return "{" + parts.joinIntoString (", ") + "}";
            }
        }

        return {};
    }

    std::unique_ptr<Node> Node::clone() const  { return cloneWith ({}); }

    std::unique_ptr<Node> Node::cloneWith (const std::map<juce::String, juce::var>& bindings) const
    {
        auto copy = std::make_unique<Node>();

        if (const auto bound = bindings.find (name); kind == Kind::Ref && bound != bindings.end())
        {
            copy->value = bound->second;   // a loop variable's element: any value, a component included
            return copy;
        }

        copy->kind = kind;
        copy->name = name;
        copy->value = value;
        copy->keys = keys;
        copy->atCall = atCall;

        const auto rebound = eachVariable();

        for (size_t i = 0; i < children.size(); ++i)
        {
            if (i == 2 && bindings.count (rebound) > 0)
            {
                auto inner = bindings;
                inner.erase (rebound);
                copy->children.push_back (children[i]->cloneWith (inner));
            }
            else
            {
                copy->children.push_back (children[i]->cloneWith (bindings));
            }
        }

        return copy;
    }

    juce::String Node::eachVariable() const
    {
        const bool each = kind == Kind::Call && atCall && name == "Each" && children.size() > 2
                       && children[1]->kind == Kind::Literal && children[1]->value.isString();
        return each ? children[1]->value.toString() : juce::String();
    }

    ClosedText closeImplicitly (const juce::String& text)
    {
        const auto s = toU32 (text);
        U32 stack;
        char32_t quote = 0;
        bool escaped = false;
        int maxDepth = 0;

        for (auto c : s)
        {
            if (escaped)                         { escaped = false; continue; }
            if (quote != 0 && c == '\\')         { escaped = true; continue; }
            if (quote != 0)                      { if (c == quote) quote = 0; continue; }
            if (c == '"' || c == '\'')           { quote = c; continue; }

            if (c == '(' || c == '[' || c == '{')
            {
                stack.push_back (c);
                maxDepth = std::max (maxDepth, (int) stack.size());
            }
            else if (! stack.empty() && ((c == ')' && stack.back() == '(') || (c == ']' && stack.back() == '[') || (c == '}' && stack.back() == '{')))
                stack.pop_back();
        }

        if (quote == 0 && stack.empty())
            return { text, false, maxDepth };

        U32 out = s;

        if (quote != 0)
        {
            if (escaped)
                out.push_back ('\\');

            out.push_back (quote);
        }

        for (auto it = stack.rbegin(); it != stack.rend(); ++it)
            out.push_back (*it == '(' ? U')' : *it == '[' ? U']' : U'}');

        return { fromU32 (out), true, maxDepth };
    }

    std::optional<Statement> parseStatement (const juce::String& text, bool allowImplicitClose)
    {
        try
        {
            auto closed = closeImplicitly (text);

            // Each bracket is at least one parse level: past the cap the parser would drop the
            // statement anyway, so skip lexing it (a deep pending tail would otherwise be re-lexed
            // on every chunk).
            if (closed.maxDepth > maxNestingDepth)
                return std::nullopt;

            if (! allowImplicitClose)
                closed = { text, false, closed.maxDepth };

            auto all = lex (closed.text);
            std::vector<Token> tokens;

            for (auto& t : all)
                if (t.type != TokenType::Newline)
                    tokens.push_back (std::move (t));

            const auto& head = tokens[0];
            const bool namesSomething = head.type == TokenType::Identifier || head.type == TokenType::ComponentName
                                     || head.type == TokenType::StateName;

            if (! namesSomething || tokens.size() < 3 || tokens[1].type != TokenType::Assign || tokens[2].type == TokenType::End)
                return std::nullopt;

            Statement statement;
            statement.name = head.text;
            statement.neededImplicitClose = closed.neededClose;

            ExpressionParser parser ({ tokens.begin() + 2, tokens.end() });
            statement.value = parser.parse();
            statement.kind = classify (head, *statement.value);
            return statement;
        }
        catch (const DepthExceeded&)
        {
            return std::nullopt;
        }
    }
}
