#include <openui_juce/openui_juce.h>
#include <openui_juce/components/markdown/MdParse.h>

using namespace openui::render::markdown;

// Milestone 5 task 2.1 (MOO-950): the Markdown parser, three profiles, safe on every prefix. Review Focus 2.
// Behaviour source: docs/plans/research/m5-reference-behaviour.md sections 14, 14.1 and 14.2.

namespace
{
    const MdProfile mpAll[] = { MdProfile::commonMark, MdProfile::textContent, MdProfile::inlineOnly };

    juce::String mpInlines (const std::vector<MdInline>& v);

    /** A compact one-line form of a document, used for equality and failure messages. */
    juce::String mpInline (const MdInline& i)
    {
        static const char* names[] = { "t", "em", "strong", "code", "link", "strike", "math", "cite" };
        auto s = juce::String (names[(int) i.kind]);

        if (i.kind == MdInline::Kind::text || i.kind == MdInline::Kind::code || i.kind == MdInline::Kind::math)
            return s + "(" + i.text.replace ("\n", "\\n") + ")";

        if (i.kind == MdInline::Kind::citation)
            return s + "(" + i.text + ";" + i.href + ")";

        return s + (i.kind == MdInline::Kind::link ? "<" + i.href + ">" : juce::String()) + "{" + mpInlines (i.children) + "}";
    }

    juce::String mpInlines (const std::vector<MdInline>& v)
    {
        juce::StringArray parts;

        for (auto& i : v)
            parts.add (mpInline (i));

        return parts.joinIntoString (" ");
    }

    juce::String mpBlock (const MdBlock& b);

    juce::String mpBlocks (const std::vector<MdBlock>& v)
    {
        juce::StringArray parts;

        for (auto& b : v)
            parts.add (mpBlock (b));

        return parts.joinIntoString (" ");
    }

    juce::String mpBlock (const MdBlock& b)
    {
        static const char* names[] = { "p", "h", "list", "quote", "code", "rule", "table" };
        auto s = juce::String (names[b.kind]);

        if (b.kind == MdBlock::heading)
            s << b.level;
        if (b.task)
            s << (b.checked ? "[x]" : "[ ]");
        if (b.kind == MdBlock::list)
            s << (b.ordered ? "#" + juce::String (b.level) : juce::String ("*"));
        if (b.kind == MdBlock::codeBlock)
            return s + "[" + b.language + "](" + b.source.replace ("\n", "\\n") + ")";
        if (b.kind == MdBlock::rule)
            return s;

        if (b.kind == MdBlock::table)
        {
            for (auto& row : b.rows)
            {
                s << " |";

                for (auto& cell : row)
                    s << " " << mpInlines (cell) << " |";
            }

            return s;
        }

        return s + "{" + mpInlines (b.inlines) + (b.children.empty() ? juce::String() : " / " + mpBlocks (b.children)) + "}";
    }

    juce::String mpDump (const juce::String& md, MdProfile p) { return mpBlocks (parseMarkdown (md, p)); }

    bool mpHas (const std::vector<MdBlock>& v, MdBlock::Kind k)
    {
        for (auto& b : v)
            if (b.kind == k || mpHas (b.children, k))
                return true;

        return false;
    }

    /** Every kind of block and inline once, plus constructs that stay open when cut. */
    const char* mpTorture =
        "# Heading one\n"
        "\n"
        "Setext two\n"
        "----------\n"
        "\n"
        "Para with *em*, _em_, **strong**, ***both***, `code`, ``co`de``, ~~gone~~, ~one~, a [link](https://a.b/c \"t\"),\n"
        "an ![img](x.png), https://auto.link/x?y=1, a [1][2] cite, $$x^2$$ math, a hard break  \n"
        "and a backslash\\\n"
        "break, and \\*escaped\\*.\n"
        "\n"
        "> quoted *em*\n"
        "> > nested\n"
        "\n"
        "- item one\n"
        "- item two\n"
        "  - nested a\n"
        "  - nested b\n"
        "1. first\n"
        "2) second\n"
        "\n"
        "***\n"
        "\n"
        "```cpp\n"
        "int x = 1;\n"
        "```\n"
        "\n"
        "~~~\n"
        "tilde fence\n"
        "~~~\n"
        "\n"
        "    indented code\n"
        "\n"
        "| a | b |\n"
        "| :-- | --: |\n"
        "| 1 | **2** |\n"
        "| 3 | 4 |\n"
        "\n"
        "$$\n"
        "x = y\n"
        "$$\n"
        "\n"
        "- [ ] open task\n"
        "- [x] done task\n"
        "\n"
        "see www.example.com/a and me@example.com or **bold *italic*** and *a **b*** [1](dest)\n"
        "\n"
        "$$\n"
        "a = b\n"
        "\n"
        "c = d\n"
        "$$\n"
        "\n"
        "last [link text](https://end.example/x)";

    juce::int64 mpTimeMs (const juce::String& md)
    {
        const auto start = juce::Time::getMillisecondCounter();

        for (auto p : mpAll)
            parseMarkdown (md, p);

        return (juce::int64) (juce::Time::getMillisecondCounter() - start);
    }

    /** Fastest of three runs: a busy machine inflates single timings, never the best one. */
    juce::int64 mpBestMs (const juce::String& md)
    {
        auto best = mpTimeMs (md);

        for (int k = 0; k < 2; ++k)
            best = juce::jmin (best, mpTimeMs (md));

        return best;
    }

    juce::String mpRepeat (const juce::String& s, int n)
    {
        juce::String out;

        for (int i = 0; i < n; ++i)
            out << s;

        return out;
    }

    /** Structural sanity that must hold for every parse: tables are rectangular, headings in range. */
    bool mpSane (const std::vector<MdBlock>& v)
    {
        for (auto& b : v)
        {
            if (b.kind == MdBlock::heading && (b.level < 1 || b.level > 6))
                return false;

            if (b.kind == MdBlock::table)
            {
                if (b.rows.empty() || b.rows[0].empty())
                    return false;

                for (auto& r : b.rows)
                    if (r.size() != b.rows[0].size())
                        return false;
            }

            if (! mpSane (b.children))
                return false;
        }

        return true;
    }
}

struct MarkdownParseTests : juce::UnitTest
{
    MarkdownParseTests() : juce::UnitTest ("Markdown parse", "render") {}

    void expectDump (const juce::String& md, MdProfile p, const juce::String& want)
    {
        const auto got = mpDump (md, p);
        expect (got == want, "md '" + md.replace ("\n", "\\n") + "' profile " + juce::String ((int) p) + ": want [" + want + "] got [" + got + "]");
    }

    void runTest() override
    {
        beginTest ("blocks: paragraph, headings, rule, quote, code, lists in commonMark");
        {
            const auto p = MdProfile::commonMark;
            expectDump ("hello world", p, "p{t(hello world)}");
            expectDump ("a\n\nb", p, "p{t(a)} p{t(b)}");
            expectDump ("# One\n## Two\n###### Six", p, "h1{t(One)} h2{t(Two)} h6{t(Six)}");
            expectDump ("####### seven", p, "p{t(####### seven)}");
            expectDump ("# Closed ##", p, "h1{t(Closed)}");
            expectDump ("Setext\n===", p, "h1{t(Setext)}");
            expectDump ("Setext\n---", p, "h2{t(Setext)}");
            expectDump ("---", p, "rule");
            expectDump ("***", p, "rule");
            expectDump ("> quote\n> more", p, "quote{ / p{t(quote more)}}");
            expectDump ("```cpp\nint x;\n```", p, "code[cpp](int x;)");
            expectDump ("~~~\nraw\n~~~", p, "code[](raw)");
            expectDump ("    indented", p, "code[](indented)");
            expectDump ("- a\n- b", p, "list*{ / p{t(a)} p{t(b)}}");
            expectDump ("3. a\n4. b", p, "list#3{ / p{t(a)} p{t(b)}}");
            expectDump ("- a\n  - b", p, "list*{ / p{t(a) / list*{ / p{t(b)}}}}");
        }

        beginTest ("inlines: emphasis, strong, code, link, escape");
        {
            const auto p = MdProfile::commonMark;
            expectDump ("*a* _b_", p, "p{em{t(a)} t( ) em{t(b)}}");
            expectDump ("**a** __b__", p, "p{strong{t(a)} t( ) strong{t(b)}}");
            expectDump ("***a***", p, "p{em{strong{t(a)}}}");
            expectDump ("**a *b* c**", p, "p{strong{t(a ) em{t(b)} t( c)}}");
            expectDump ("`x < y`", p, "p{code(x < y)}");
            expectDump ("``a`b``", p, "p{code(a`b)}");
            expectDump ("[hi *x*](http://a.b \"title\")", p, "p{link<http://a.b>{t(hi ) em{t(x)}}}");
            expectDump ("![alt](pic.png)", p, "p{link<pic.png>{t(alt)}}");
            expectDump ("\\*not\\* \\[x\\]", p, "p{t(*not* [x])}");
            expectDump ("snake_case_word", p, "p{t(snake_case_word)}");
            expectDump ("2 * 3 * 4", p, "p{t(2 * 3 * 4)}");
        }

        beginTest ("breaks: soft in commonMark and inlineOnly, hard everywhere, every newline in textContent");
        {
            expectDump ("a\nb", MdProfile::commonMark, "p{t(a b)}");
            expectDump ("a\nb", MdProfile::inlineOnly, "p{t(a b)}");
            expectDump ("a\nb", MdProfile::textContent, "p{t(a\\nb)}");
            expectDump ("a  \nb", MdProfile::commonMark, "p{t(a\\nb)}");
            expectDump ("a\\\nb", MdProfile::commonMark, "p{t(a\\nb)}");
        }

        beginTest ("table only under GFM");
        {
            const juce::String md = "| a | b |\n| --- | :-: |\n| 1 | **2** |\n| 3 |";
            expectDump (md, MdProfile::textContent, "table | t(a) | t(b) | | t(1) | strong{t(2)} | | t(3) |  |");
            expectDump (md, MdProfile::inlineOnly, "table | t(a) | t(b) | | t(1) | strong{t(2)} | | t(3) |  |");
            expect (! mpHas (parseMarkdown (md, MdProfile::commonMark), MdBlock::table), "commonMark has no tables");
            expect (mpHas (parseMarkdown (md, MdProfile::commonMark), MdBlock::paragraph), "commonMark keeps it as text");
        }

        beginTest ("strike only for double tilde");
        {
            expectDump ("~~gone~~", MdProfile::textContent, "p{strike{t(gone)}}");
            expectDump ("~~gone~~", MdProfile::inlineOnly, "p{strike{t(gone)}}");
            expectDump ("~one~", MdProfile::textContent, "p{t(~one~)}");
            expectDump ("~one~", MdProfile::inlineOnly, "p{t(~one~)}");
            expectDump ("~~gone~~", MdProfile::commonMark, "p{t(~~gone~~)}");
        }

        beginTest ("autolinks only under GFM");
        {
            expectDump ("see https://a.b/c?d=1.", MdProfile::textContent, "p{t(see ) link<https://a.b/c?d=1>{t(https://a.b/c?d=1)} t(.)}");
            expectDump ("see https://a.b/c", MdProfile::commonMark, "p{t(see https://a.b/c)}");
        }

        beginTest ("citations: [n] runs, inline profiles only (research 14.1 and the shipped remarkCitations)");
        {
            expectDump ("fact [1][2] and [3].", MdProfile::inlineOnly, "p{t(fact ) cite([1][2];1,2) t(and ) cite([3];3) t(.)}");
            expectDump ("fact [1].", MdProfile::textContent, "p{t(fact ) cite([1];1) t(.)}");
            expectDump ("fact [1].", MdProfile::commonMark, "p{t(fact [1].)}");
            expectDump ("half [1", MdProfile::inlineOnly, "p{t(half [1)}");
            expectDump ("not [a1]", MdProfile::inlineOnly, "p{t(not [a1])}");
        }

        beginTest ("math: $$ kept as source in textContent only");
        {
            expectDump ("$$x^2$$", MdProfile::textContent, "p{math(x^2)}");
            expectDump ("$$\nx = y\n$$", MdProfile::textContent, "p{math(x = y)}");
            expectDump ("$x$", MdProfile::textContent, "p{t($x$)}");
            expectDump ("$$x^2$$", MdProfile::commonMark, "p{t($$x^2$$)}");
            expectDump ("$$x^2", MdProfile::textContent, "p{t($$x^2)}");
        }

        beginTest ("inlineOnly flattens headings, lists, quotes and paragraphs into one inline run, keeps code, tables, rules");
        {
            expectDump ("# Head\n\npara *x*\n\n- a\n- b\n\n> q", MdProfile::inlineOnly, "p{t(Head para ) em{t(x)} t( a b)} quote{ / p{t(q)}}");
            expect (! mpHas (parseMarkdown ("# H\n- a", MdProfile::inlineOnly), MdBlock::heading), "no heading");
            expect (! mpHas (parseMarkdown ("# H\n- a", MdProfile::inlineOnly), MdBlock::list), "no list");
            expectDump ("a\n\n```\nc\n```\n\nb", MdProfile::inlineOnly, "p{t(a)} code[](c) p{t(b)}");
        }

        beginTest ("openFenceIsPlainUntilClosed");
        {
            for (auto p : mpAll)
            {
                for (auto open : { "``", "```", "```cpp", "```cpp\nint x = 1;", "~~~\nraw\n", "```cpp\nint x = 1;\n``" })
                {
                    const auto blocks = parseMarkdown (open, p);
                    expect (! mpHas (blocks, MdBlock::codeBlock), "open fence is not code: " + juce::String (open).replace ("\n", "\\n"));
                    expect (mpHas (blocks, MdBlock::paragraph), "open fence shows as text");
                }

                const auto closed = parseMarkdown ("```cpp\nint x = 1;\n```", p);
                expect (closed.size() == 1 && closed[0].kind == MdBlock::codeBlock && closed[0].language == "cpp"
                            && closed[0].source == "int x = 1;", "closed fence is code");
            }

            expect (mpDump ("```cpp\nint x", MdProfile::commonMark).contains ("```cpp"), "the fence text stays visible");
            expect (mpDump ("a\n```\nb", MdProfile::commonMark).contains ("b"), "text after an open fence is kept");
        }

        beginTest ("halfTableIsPlainUntilDelimiterRow");
        {
            for (auto md : { "| a | b |", "| a | b |\n", "| a | b |\n|", "| a | b |\n| -", "| a | b |\n| --- |", "| a | b |\n| --- | x |", "a | b\nnot a delimiter" })
            {
                const auto blocks = parseMarkdown (md, MdProfile::textContent);
                expect (! mpHas (blocks, MdBlock::table), "no table yet: " + juce::String (md).replace ("\n", "\\n"));
                expect (mpHas (blocks, MdBlock::paragraph), "shown as text");
            }

            for (auto md : { "| a | b |\n| --- | --- |", "| a | b |\n|---|---|\n| 1", "a | b\n--|--\n1 | 2" })
                expect (mpHas (parseMarkdown (md, MdProfile::textContent), MdBlock::table), "table once the delimiter row is whole: " + juce::String (md).replace ("\n", "\\n"));

            const auto t = parseMarkdown ("| a | b |\n| --- | --- |\n| 1", MdProfile::textContent);
            expect (t.size() == 1 && t[0].rows.size() == 2 && t[0].rows[1].size() == 2, "half body row padded to the header width");
        }

        beginTest ("linkWithoutParenIsPlain");
        {
            for (auto p : mpAll)
                for (auto md : { "[text]", "[text](", "[1](", "[1](dest", "[1] (dest", "[text](dest", "[text](dest \"t", "[text] (dest)", "[text", "![alt](pic.png" })
                {
                    const auto got = mpDump (md, p);
                    expect (! got.contains ("link"), "no link yet: " + juce::String (md) + " -> " + got);
                }

            expectDump ("[text](http://x)", MdProfile::commonMark, "p{link<http://x>{t(text)}}");
            expectDump ("[a](b)(c)", MdProfile::commonMark, "p{link<b>{t(a)} t((c))}");
        }

        beginTest ("unclosedEmphasisIsPlain");
        {
            for (auto p : mpAll)
                for (auto md : { "**bold", "*a", "_a", "__a", "***a", "`code", "``a`", "a * b", "**a **", "** a**" })
                {
                    const auto got = mpDump (md, p);
                    expect (got == "p{t(" + juce::String (md) + ")}", "plain until closed: " + juce::String (md) + " -> " + got);
                }

            expectDump ("~~a", MdProfile::textContent, "p{t(~~a)}");
            expectDump ("**bold**", MdProfile::commonMark, "p{strong{t(bold)}}");
        }


        beginTest ("emphasis nests by the CommonMark delimiter rules");
        {
            const auto p = MdProfile::commonMark;
            expectDump ("**bold *italic***", p, "p{strong{t(bold ) em{t(italic)}}}");
            expectDump ("*a **b***", p, "p{em{t(a ) strong{t(b)}}}");
            expectDump ("***a** b*", p, "p{em{strong{t(a)} t( b)}}");
            expectDump ("*a **b** c*", p, "p{em{t(a ) strong{t(b)} t( c)}}");
            expectDump ("**a*", p, "p{t(*) em{t(a)}}");
            expectDump ("*foo**bar**baz*", p, "p{em{t(foo) strong{t(bar)} t(baz)}}");
            expectDump ("_a_b", p, "p{t(_a_b)}");
            expectDump ("**bold *italic*", p, "p{t(**bold ) em{t(italic)}}");
            expectDump ("~~a **b** c~~", MdProfile::textContent, "p{strike{t(a ) strong{t(b)} t( c)}}");
        }

        beginTest ("task lists under GFM only");
        {
            expectDump ("- [ ] todo\n- [x] done\n- [X] DONE", MdProfile::textContent, "list*{ / p[ ]{t(todo)} p[x]{t(done)} p[x]{t(DONE)}}");
            expectDump ("- [ ] todo", MdProfile::commonMark, "list*{ / p{t([ ] todo)}}");

            for (auto half : { "- [", "- [ ", "- [ ]", "- [x]", "- [ ] ", "- [y] a" })
            {
                const auto blocks = parseMarkdown (half, MdProfile::textContent);
                expect (blocks.empty() || blocks[0].children.empty() || ! blocks[0].children[0].task, "not a task yet: " + juce::String (half));
            }

            expectDump ("- [ ]", MdProfile::textContent, "list*{ / p{t([ ])}}");
            expect (mpDump ("- [ ] a", MdProfile::inlineOnly).contains ("[ ] a"), "inlineOnly keeps the task marker as text");
        }

        beginTest ("autolinks: www. and email under GFM");
        {
            const auto p = MdProfile::textContent;
            expectDump ("see www.example.com/a.", p, "p{t(see ) link<http://www.example.com/a>{t(www.example.com/a)} t(.)}");
            expectDump ("mail me@example.com now", p, "p{t(mail ) link<mailto:me@example.com>{t(me@example.com)} t( now)}");
            expectDump ("me@example.com.", p, "p{link<mailto:me@example.com>{t(me@example.com)} t(.)}");

            for (auto half : { "www.", "www", "me@", "me@example", "me@example.", "me@.com", "@example.com", "x www.a" })
                expect (! mpDump (half, p).contains ("link") || juce::String (half) == "x www.a", "not a link yet: " + juce::String (half));

            expectDump ("www.example.com", MdProfile::commonMark, "p{t(www.example.com)}");
            expectDump ("me@example.com", MdProfile::commonMark, "p{t(me@example.com)}");
            expectDump ("awww.example.com", p, "p{t(awww.example.com)}");
        }

        beginTest ("block math: $$ on its own lines, across blank lines, plain until closed");
        {
            const auto p = MdProfile::textContent;
            expectDump ("$$\nx = y\n\nz\n$$", p, "p{math(x = y\\n\\nz)}");
            expectDump ("a\n\n$$\nx\n$$\n\nb", p, "p{t(a)} p{math(x)} p{t(b)}");

            for (auto open : { "$$", "$$\nx", "$$\nx\n\ny", "$$\nx\n$" })
            {
                const auto blocks = parseMarkdown (open, p);
                expect (! mpDump (open, p).contains ("math"), "plain until closed: " + juce::String (open).replace ("\n", "\\n"));
                expect (! blocks.empty(), "still shows text");
            }

            expectDump ("$$\nx\n$$", MdProfile::commonMark, "p{t($$ x $$)}");
        }

        beginTest ("everyPrefixOfTheTortureDocParses");
        {
            const juce::String doc (mpTorture);

            for (auto p : mpAll)
            {
                const auto full = parseMarkdown (doc, p);
                expect (! full.empty() && mpSane (full), "the whole document parses to sane blocks");

                int insane = 0;

                for (int n = 0; n <= doc.length(); ++n)
                {
                    try
                    {
                        const auto blocks = parseMarkdown (doc.substring (0, n), p);

                        if (! mpSane (blocks))
                            ++insane;
                    }
                    catch (...)
                    {
                        expect (false, "threw on prefix " + juce::String (n));
                        break;
                    }
                }

                expectEquals (insane, 0);
                expect (mpBlocks (parseMarkdown (doc, p)) == mpBlocks (full), "parsing is deterministic");
            }

            // Every construct the torture document holds is found by some profile.
            const auto text = parseMarkdown (doc, MdProfile::textContent);

            for (auto k : { MdBlock::paragraph, MdBlock::heading, MdBlock::list, MdBlock::quote, MdBlock::codeBlock, MdBlock::rule, MdBlock::table })
                expect (mpHas (text, k), "torture holds block kind " + juce::String ((int) k));

            const auto dump = mpBlocks (text);

            for (auto s : { "em{", "strong{", "code(", "link<", "strike{", "math(", "cite(" })
                expect (dump.contains (s), "torture holds inline " + juce::String (s));
        }

        beginTest ("never throws and stays fast on hostile input");
        {
            const juce::String hostile[] = {
                mpRepeat ("*a ", 20000), mpRepeat ("_a ", 20000), mpRepeat ("`a ", 20000), mpRepeat ("[a](b ", 20000),
                mpRepeat ("[", 20000), mpRepeat ("> ", 20000) + "x", mpRepeat ("- ", 20000) + "x", mpRepeat ("  ", 20000) + "- x",
                mpRepeat ("| a ", 5000) + "|\n" + mpRepeat ("| - ", 5000) + "|\n" + mpRepeat ("| 1 ", 5000) + "|",
                mpRepeat ("$$ ", 20000), mpRepeat ("~~a ", 20000), mpRepeat (juce::String::fromUTF8 ("\xF0\x9F\x98\x80 *x* "), 5000), juce::String ("\0x", 2),
                mpRepeat ("**a *b ", 5000), mpRepeat ("[1]", 20000), mpRepeat ("```\n", 5001), mpRepeat ("* ", 20000) };

            for (auto& md : hostile)
                expect (mpTimeMs (md) < 2000, "hostile input of " + juce::String (md.length()) + " chars finishes in under 2 s");

            // Scaling: four times the input must not cost much more than eight times the time (linear, not quadratic).
            struct Gen { const char* name; juce::String (*make) (int); };
            const Gen gens[] = {
                { "autolink then close parens", [] (int n) { return "http://a" + mpRepeat (")", n); } },
                { "autolink dots", [] (int n) { return "http://a" + mpRepeat (".", n); } },
                { "www run", [] (int n) { return mpRepeat ("www.a ", n); } },
                { "email local part without at", [] (int n) { return mpRepeat ("a.", n); } },
                { "emails", [] (int n) { return mpRepeat ("a@b.c ", n); } },
                { "mismatched emphasis closers", [] (int n) { return mpRepeat ("*a**b", n); } },
                { "underscore closers", [] (int n) { return mpRepeat ("_a*", n); } },
                { "deep nesting", [] (int n) { return mpRepeat ("*a ", n) + mpRepeat ("a* ", n); } },
                { "strong then em", [] (int n) { return mpRepeat ("**a *b ", n); } },
                { "task items", [] (int n) { return mpRepeat ("- [ ] a\n", n); } },
                { "open block math", [] (int n) { return "$$\n" + mpRepeat ("x\n\n", n); } },
                { "many block math", [] (int n) { return mpRepeat ("$$\nx\n$$\n", n); } },
                { "quote lines", [] (int n) { return mpRepeat ("> a\n", n); } } };

            for (auto& g : gens)
            {
                const auto small = mpBestMs (g.make (2500)), big = mpBestMs (g.make (10000));
                expect (big <= 8 * juce::jmax<juce::int64> (small, 10) + 50 && big < 1500,
                        juce::String (g.name) + " scales linearly: " + juce::String (small) + " ms then " + juce::String (big) + " ms");
            }

            expect (parseMarkdown ({}, MdProfile::commonMark).empty(), "empty input gives no blocks");
            expect (parseMarkdown ("\n\n  \n", MdProfile::textContent).empty(), "blank input gives no blocks");
        }
    }
};

static MarkdownParseTests markdownParseTests;
