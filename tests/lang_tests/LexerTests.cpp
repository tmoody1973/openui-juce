#include <openui_juce/openui_juce.h>

using namespace openui::lang;

class LexerTests final : public juce::UnitTest
{
public:
    LexerTests() : juce::UnitTest ("Lexer", "lang") {}

    /** Token types and texts, End excluded: "Number:1 Op:- Number:2". */
    static juce::String shape (const juce::String& text)
    {
        static const char* names[] = { "Identifier", "ComponentName", "StateName", "FunctionName", "String", "Number",
                                       "True", "False", "Null", "Op", "LParen", "RParen", "LBracket", "RBracket",
                                       "LBrace", "RBrace", "Comma", "Colon", "Question", "Dot", "Assign", "Newline", "End" };
        juce::StringArray parts;

        for (const auto& t : lex (text))
            if (t.type != TokenType::End)
                parts.add (juce::String (names[(int) t.type]) + ":" + t.text);

        return parts.joinIntoString (" ");
    }

    void runTest() override
    {
        beginTest ("double-quoted strings use JSON escapes");
        auto tokens = lex (R"x("q\"d\\b\ttA")x");
        expect (tokens.size() == 2 && tokens[0].type == TokenType::String);
        expectEquals (tokens[0].value.toString(), juce::String ("q\"d\\b\ttA"));

        beginTest ("single-quoted strings: \\' \\\\ \\n \\t, other escapes kept as is");
        tokens = lex (R"x('it\'s \q x\ny')x");
        expectEquals (tokens[0].value.toString(), juce::String ("it's q x\ny"));

        beginTest ("minus after a value is an operator; otherwise it starts a number");
        expectEquals (shape ("1 -2"), juce::String ("Number:1 Op:- Number:2"));
        expectEquals (shape ("[1, -5]"), juce::String ("LBracket:[ Number:1 Comma:, Number:-5 RBracket:]"));
        expectEquals (shape ("{} -1"), juce::String ("LBrace:{ RBrace:} Number:-1"));

        beginTest ("1. is a number then a member-access dot");
        expectEquals (shape ("1."), juce::String ("Number:1 Dot:."));

        beginTest ("a dangling exponent is consumed and is not a usable number");
        tokens = lex ("1e");
        expect (tokens[0].type == TokenType::Number && tokens[0].value.isVoid());
        expectEquals (tokens[0].text, juce::String ("1e"));

        beginTest ("single & and | mean && and ||");
        expectEquals (shape ("a & b | c"), juce::String ("Identifier:a Op:&& Identifier:b Op:|| Identifier:c"));

        beginTest ("unknown characters are skipped");
        expectEquals (shape ("a;b"), juce::String ("Identifier:a Identifier:b"));

        beginTest ("\\r\\n is one newline");
        expectEquals (shape ("a\r\nb"), juce::String ("Identifier:a Newline:\n Identifier:b"));

        beginTest ("names: state, function, component, reference");
        expectEquals (shape ("$x @Each Stack stack _a"),
                      juce::String ("StateName:$x FunctionName:Each ComponentName:Stack Identifier:stack Identifier:_a"));

        beginTest ("operators and keywords");
        expectEquals (shape ("a == b != c >= d <= e = !f ? true : null"),
                      juce::String ("Identifier:a Op:== Identifier:b Op:!= Identifier:c Op:>= Identifier:d Op:<= "
                                    "Identifier:e Assign:= Op:! Identifier:f Question:? True:true Colon:: Null:null"));

        beginTest ("an unterminated string is lexed to the end of the text");
        tokens = lex ("\"abc");
        expect (tokens[0].type == TokenType::String);
        expectEquals (tokens[0].value.toString(), juce::String ("abc"));
    }
};

static LexerTests lexerTests;
