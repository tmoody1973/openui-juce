#include <openui_juce/openui_juce.h>

using namespace openui::lang;

// MOO-950: the Markdown parser and its three profiles. Expected trees follow the CommonMark 0.31.2 spec examples
// and the GFM spec for tables, task items, strikethrough and autolink literals.

namespace
{
    juce::String mdTree (const juce::String& source, MarkdownProfile profile = MarkdownProfile::commonMark)
    {
        return markdownTreeText (parseMarkdown (source, profile));
    }

    juce::String mdLines (std::initializer_list<const char*> lines)
    {
        juce::StringArray a;

        for (auto* l : lines)
            a.add (l);

        return a.joinIntoString ("\n");
    }

    /** A reply that uses every construct, for the cut-at-every-character test. */
    const char* const mdCorpus =
        "# Release notes\n"
        "\n"
        "Sixteen now has **swing** and a _filter_ on every pad. See [the guide](https://openui.com/guide \"Guide\")\n"
        "or www.example.com, and `pad3_cutoff` for the parameter.\n"
        "\n"
        "## What changed\n"
        "\n"
        "- [x] pads keep their state\n"
        "- [ ] ~~old~~ new *nested **strong** text*\n"
        "  - a nested item with <https://juce.com>\n"
        "\n"
        "1. first\n"
        "2. second\n"
        "\n"
        "> A quote that runs\n"
        "lazily on.\n"
        "\n"
        "| Pad | Level | Pan |\n"
        "|:----|------:|:---:|\n"
        "| 1   | -6 dB | L   |\n"
        "| 2 \\| 3 | 0 dB | C |\n"
        "\n"
        "```cpp\n"
        "auto x = 1;\n"
        "```\n"
        "\n"
        "$$\n"
        "L = 10 \\log_{10} x\n"
        "$$\n"
        "\n"
        "Inline $$a^2$$ math, $5 is money, &copy; 2026 \\*literal\\*.\n"
        "Title\n"
        "-----\n"
        "***\n"
        "    indented code\n"
        "[ref link][r]\n"
        "\n"
        "[r]: https://example.com/ref\n";
}

class MarkdownTests final : public juce::UnitTest
{
public:
    MarkdownTests() : juce::UnitTest ("Markdown", "lang") {}

    void runTest() override
    {
        beginTest ("headings and paragraphs (CommonMark 4.2, 4.3, 4.8)");
        expectEquals (mdTree ("# Title\n\nHello *world*"),
                      mdLines ({ "heading 1", "  text \"Title\"", "paragraph", "  text \"Hello \"", "  emphasis", "    text \"world\"" }));
        expectEquals (mdTree ("### closed ###"), mdLines ({ "heading 3", "  text \"closed\"" }));
        expectEquals (mdTree ("#no space"), mdLines ({ "paragraph", "  text \"#no space\"" }));
        expectEquals (mdTree ("Title\n===\n\nSub\n---"),
                      mdLines ({ "heading 1", "  text \"Title\"", "heading 2", "  text \"Sub\"" }));

        beginTest ("emphasis and strong follow the flanking rules (CommonMark 6.2)");
        expectEquals (mdTree ("**bold** and _it_"),
                      mdLines ({ "paragraph", "  strong", "    text \"bold\"", "  text \" and \"", "  emphasis", "    text \"it\"" }));
        expectEquals (mdTree ("***both***"), mdLines ({ "paragraph", "  emphasis", "    strong", "      text \"both\"" }));
        expectEquals (mdTree ("snake_case_name"), mdLines ({ "paragraph", "  text \"snake_case_name\"" }));
        expectEquals (mdTree ("a * not emphasis *"), mdLines ({ "paragraph", "  text \"a * not emphasis *\"" }));
        expectEquals (mdTree ("*a **b** c*"),
                      mdLines ({ "paragraph", "  emphasis", "    text \"a \"", "    strong", "      text \"b\"", "    text \" c\"" }));
        expectEquals (mdTree ("*foo**bar**baz*"),
                      mdLines ({ "paragraph", "  emphasis", "    text \"foo\"", "    strong", "      text \"bar\"", "    text \"baz\"" }));

        beginTest ("code spans (CommonMark 6.1)");
        expectEquals (mdTree ("`a` and `` b`c ``"),
                      mdLines ({ "paragraph", "  code \"a\"", "  text \" and \"", "  code \"b`c\"" }));
        expectEquals (mdTree ("`*not emphasis*`"), mdLines ({ "paragraph", "  code \"*not emphasis*\"" }));

        beginTest ("links, autolinks and reference definitions (CommonMark 6.3, 6.5, 4.7)");
        expectEquals (mdTree ("[OpenUI](https://openui.com \"Home\")"),
                      mdLines ({ "paragraph", "  link \"https://openui.com\" title=\"Home\"", "    text \"OpenUI\"" }));
        expectEquals (mdTree ("[a](<b c>)"), mdLines ({ "paragraph", "  link \"b c\"", "    text \"a\"" }));
        expectEquals (mdTree ("<https://juce.com>"), mdLines ({ "paragraph", "  link \"https://juce.com\"", "    text \"https://juce.com\"" }));
        expectEquals (mdTree ("<me@example.com>"), mdLines ({ "paragraph", "  link \"mailto:me@example.com\"", "    text \"me@example.com\"" }));
        expectEquals (mdTree ("[a][r] and [r]\n\n[r]: /url \"T\""),
                      mdLines ({ "paragraph", "  link \"/url\" title=\"T\"", "    text \"a\"", "  text \" and \"",
                                 "  link \"/url\" title=\"T\"", "    text \"r\"" }));
        expectEquals (mdTree ("[a [b](c)](d)"),
                      mdLines ({ "paragraph", "  text \"[a \"", "  link \"c\"", "    text \"b\"", "  text \"](d)\"" }));
        expectEquals (mdTree ("![alt *x*](i.png)"),
                      mdLines ({ "paragraph", "  image \"i.png\"", "    text \"alt \"", "    emphasis", "      text \"x\"" }));

        beginTest ("GFM autolink literals in the GFM profiles only");
        expectEquals (mdTree ("see www.example.com.", MarkdownProfile::fullText),
                      mdLines ({ "paragraph", "  text \"see \"", "  link \"http://www.example.com\"", "    text \"www.example.com\"",
                                 "  text \".\"" }));
        expectEquals (mdTree ("(https://a.b/c_(d))", MarkdownProfile::fullText),
                      mdLines ({ "paragraph", "  text \"(\"", "  link \"https://a.b/c_(d)\"", "    text \"https://a.b/c_(d)\"",
                                 "  text \")\"" }));
        expectEquals (mdTree ("see www.example.com."), mdLines ({ "paragraph", "  text \"see www.example.com.\"" }));

        beginTest ("lists: tight, loose, nested, ordered start, task items (CommonMark 5.2, 5.3; GFM 5.3)");
        expectEquals (mdTree ("- one\n- two\n\n3. a\n4. b"),
                      mdLines ({ "bulletList", "  item", "    paragraph", "      text \"one\"", "  item", "    paragraph",
                                 "      text \"two\"", "orderedList start=3", "  item", "    paragraph", "      text \"a\"",
                                 "  item", "    paragraph", "      text \"b\"" }));
        expectEquals (mdTree ("- a\n\n- b"),
                      mdLines ({ "bulletList loose", "  item", "    paragraph", "      text \"a\"", "  item", "    paragraph",
                                 "      text \"b\"" }));
        expectEquals (mdTree ("- a\n  - b\n- c"),
                      mdLines ({ "bulletList", "  item", "    paragraph", "      text \"a\"", "    bulletList", "      item",
                                 "        paragraph", "          text \"b\"", "  item", "    paragraph", "      text \"c\"" }));
        expectEquals (mdTree ("- a\n+ b"),
                      mdLines ({ "bulletList", "  item", "    paragraph", "      text \"a\"", "bulletList", "  item", "    paragraph",
                                 "      text \"b\"" }));
        expectEquals (mdTree ("- [ ] todo\n- [x] done", MarkdownProfile::fullText),
                      mdLines ({ "bulletList", "  item [ ]", "    paragraph", "      text \"todo\"", "  item [x]", "    paragraph",
                                 "      text \"done\"" }));
        expectEquals (mdTree ("- [ ] todo"), mdLines ({ "bulletList", "  item", "    paragraph", "      text \"[ ] todo\"" }));
        expectEquals (mdTree ("text\n2. not a list"), mdLines ({ "paragraph", "  text \"text\"", "  softBreak", "  text \"2. not a list\"" }));
        expectEquals (mdTree ("- a\n- - -"), mdLines ({ "bulletList", "  item", "    paragraph", "      text \"a\"", "rule" }));

        beginTest ("code blocks, quotes and rules (CommonMark 4.1, 4.4, 4.5, 5.1)");
        expectEquals (mdTree ("```cpp\nint x;\n\nint y;\n```\nafter"),
                      mdLines ({ "code info=\"cpp\" \"int x;\\n\\nint y;\"", "paragraph", "  text \"after\"" }));
        expectEquals (mdTree ("    code\n      more\n\npara"), mdLines ({ "code \"code\\n  more\"", "paragraph", "  text \"para\"" }));
        expectEquals (mdTree ("para\n    not code"), mdLines ({ "paragraph", "  text \"para\"", "  softBreak", "  text \"not code\"" }));
        expectEquals (mdTree ("> quoted\nlazy"),
                      mdLines ({ "quote", "  paragraph", "    text \"quoted\"", "    softBreak", "    text \"lazy\"" }));
        expectEquals (mdTree ("a\n\n***\n\nb"), mdLines ({ "paragraph", "  text \"a\"", "rule", "paragraph", "  text \"b\"" }));

        beginTest ("GFM tables with alignment and escaped pipes; plain text under CommonMark");
        expectEquals (mdTree ("| a | b |\n|:--|--:|\n| 1 \\| 2 | 3 |\nnext", MarkdownProfile::fullText),
                      mdLines ({ "table", "  row", "    cell", "      text \"a\"", "    cell", "      text \"b\"", "  row", "    cell",
                                 "      text \"1 | 2\"", "    cell", "      text \"3\"", "  row", "    cell", "      text \"next\"",
                                 "    cell" }));
        expect (parseMarkdown ("| a | b |\n|:--|--:|", MarkdownProfile::fullText).blocks[0].aligns
                == std::vector<MdBlock::Align> { MdBlock::Align::left, MdBlock::Align::right });
        expectEquals (mdTree ("| a |\n| - |"), mdLines ({ "paragraph", "  text \"| a |\"", "  softBreak", "  text \"| - |\"" }));

        beginTest ("strikethrough: two tildes only, GFM profiles only (singleTilde false)");
        expectEquals (mdTree ("~~gone~~ ~kept~ ~$886K", MarkdownProfile::fullText),
                      mdLines ({ "paragraph", "  strike", "    text \"gone\"", "  text \" ~kept~ ~$886K\"" }));
        expectEquals (mdTree ("~~gone~~"), mdLines ({ "paragraph", "  text \"~~gone~~\"" }));

        beginTest ("math: $$ inline and as a block in fullText; a single $ is text (singleDollarTextMath false)");
        expectEquals (mdTree ("$$E=mc^2$$ costs $5 or $6", MarkdownProfile::fullText),
                      mdLines ({ "paragraph", "  math \"E=mc^2\"", "  text \" costs $5 or $6\"" }));
        expectEquals (mdTree ("$$\nx^2\n$$\nafter", MarkdownProfile::fullText),
                      mdLines ({ "math \"x^2\"", "paragraph", "  text \"after\"" }));
        expectEquals (mdTree ("$$x$$", MarkdownProfile::inlineText), mdLines ({ "paragraph", "  text \"$$x$$\"" }));
        expectEquals (mdTree ("$$x$$"), mdLines ({ "paragraph", "  text \"$$x$$\"" }));

        beginTest ("line breaks: every line ending in fullText; two spaces or a backslash elsewhere");
        expectEquals (mdTree ("a\nb", MarkdownProfile::fullText), mdLines ({ "paragraph", "  text \"a\"", "  hardBreak", "  text \"b\"" }));
        expectEquals (mdTree ("a\nb", MarkdownProfile::inlineText), mdLines ({ "paragraph", "  text \"a\"", "  softBreak", "  text \"b\"" }));
        expectEquals (mdTree ("a  \nb\\\nc"),
                      mdLines ({ "paragraph", "  text \"a\"", "  hardBreak", "  text \"b\"", "  hardBreak", "  text \"c\"" }));

        beginTest ("inlineText flattens blocks into one paragraph joined by spaces");
        expectEquals (mdTree ("# Head\n\n- one **two**\n- three", MarkdownProfile::inlineText),
                      mdLines ({ "paragraph", "  text \"Head one \"", "  strong", "    text \"two\"", "  text \" three\"" }));
        expectEquals (mdTree ("", MarkdownProfile::inlineText), juce::String());

        beginTest ("entities and backslash escapes (CommonMark 2.4, 2.5)");
        expectEquals (mdTree ("&copy; \\*not\\* &#35; &#x41; &bogus;"), juce::String (juce::CharPointer_UTF8 ("paragraph\n  text \"\xc2\xa9 *not* # A &bogus;\"")));

        beginTest ("plain text: what a reader sees, for the accessible title");
        expectEquals (markdownPlainText (parseMarkdown ("# Hi\n\nSome **bold** [link](u)\n- one\n- two", MarkdownProfile::fullText)),
                      juce::String ("Hi\nSome bold link\none\ntwo"));

        beginTest ("prefix-safe: a construct that is not closed stays plain text");
        {
            const std::pair<const char*, const char*> open[] = {
                { "**bo", "paragraph\n  text \"**bo\"" },
                { "`co", "paragraph\n  text \"`co\"" },
                { "[t](/gui", "paragraph\n  text \"[t](/gui\"" },
                { "$$x", "paragraph\n  text \"$$x\"" },
                { "~~st", "paragraph\n  text \"~~st\"" },
                { "<https://ju", "paragraph\n  text \"<https://ju\"" },
                { "&co", "paragraph\n  text \"&co\"" },
            };

            for (const auto& [source, tree] : open)
                expectEquals (mdTree (source, MarkdownProfile::fullText), juce::String (tree), source);

            expectEquals (mdTree ("```\nint", MarkdownProfile::fullText), juce::String ("code \"int\""),
                          "an open fence runs to the end, as CommonMark requires");
        }

        beginTest ("cut at every character: every prefix parses in every profile, the same each time, and the last is the one-shot parse");
        {
            const juce::String corpus { juce::CharPointer_UTF8 (mdCorpus) };
            const auto chars = corpus.length();
            int prefixes = 0, threw = 0, unstable = 0;

            for (auto profile : { MarkdownProfile::commonMark, MarkdownProfile::fullText, MarkdownProfile::inlineText })
            {
                for (int n = 0; n <= chars; ++n)
                {
                    const auto prefix = corpus.substring (0, n);
                    ++prefixes;

                    try
                    {
                        const auto a = parseMarkdown (prefix, profile);
                        const auto b = parseMarkdown (prefix, profile);
                        unstable += a == b ? 0 : 1;
                        markdownTreeText (a);
                        markdownPlainText (a);
                    }
                    catch (const std::exception& e)
                    {
                        if (threw++ == 0)
                            logMessage ("first throw at " + juce::String (n) + " characters: " + e.what());
                    }
                    catch (...)
                    {
                        ++threw;
                    }
                }

                expect (parseMarkdown (corpus.substring (0, chars), profile) == parseMarkdown (corpus, profile));
            }

            logMessage ("markdown prefixes: " + juce::String (prefixes) + " parsed, " + juce::String (threw) + " threw, "
                        + juce::String (unstable) + " unstable");
            expectEquals (threw, 0);
            expectEquals (unstable, 0);
            expectEquals (prefixes, 3 * (chars + 1));

            const auto full = mdTree (corpus, MarkdownProfile::fullText);
            for (const char* part : { "heading 1", "strong", "link \"https://openui.com/guide\" title=\"Guide\"",
                                      "link \"http://www.example.com\"", "item [x]", "strike", "orderedList start=1", "quote",
                                      "table", "code info=\"cpp\"", "math \"L = 10 \\log_{10} x\"", "math \"a^2\"", "heading 2",
                                      "rule", "code \"indented code\"", "link \"https://example.com/ref\"" })
                expect (full.contains (part), juce::String ("the corpus has ") + part + "\n" + full);
        }
    }
};

static MarkdownTests markdownTests;
