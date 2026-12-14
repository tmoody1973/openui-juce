#include <openui_juce/openui_juce.h>
#include <openui_juce/components/markdown/MdLayout.h>

using namespace openui::render::markdown;

// Milestone 5 task 2.2 (MOO-950): Markdown layout with AttributedString and TextLayout, cached. Behaviour source:
// docs/plans/research/m5-reference-behaviour.md section 14 (spacing) and 14.1. The tests paint into a juce::Image: no window.
// No timing assertions; the cache is checked by counting the layouts it actually computed.

namespace
{
    using openui::theme::Theme;
    using openui::theme::Tokens;
    using openui::theme::tokensFor;

    const int mlWidth = 600;

    int mlHeight (const juce::String& md, MdProfile p, int width = mlWidth)
    {
        MdLayout l;
        l.setMarkdown (md, p);
        return l.heightFor (width);
    }

    juce::Image mlRender (MdLayout& l, int w, int h, const Tokens& t)
    {
        juce::Image img (juce::Image::ARGB, w, h, true);
        juce::Graphics g (img);
        g.fillAll (t.panel);
        l.paint (g, { 0, 0, w, h });
        return img;
    }

    /** The pixel is clearly not the background (summed channel distance). */
    bool mlInked (const juce::Image& img, int x, int y, juce::Colour bg)
    {
        const auto c = img.getPixelAt (x, y);
        const int d = std::abs ((int) c.getRed() - (int) bg.getRed()) + std::abs ((int) c.getGreen() - (int) bg.getGreen())
                    + std::abs ((int) c.getBlue() - (int) bg.getBlue());
        return d > 150;
    }

    /** The ink bounds of everything in `area` of the image (empty when nothing is drawn). */
    juce::Rectangle<int> mlInk (const juce::Image& img, juce::Colour bg, juce::Rectangle<int> area)
    {
        juce::Rectangle<int> r;

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                if (mlInked (img, x, y, bg))
                    r = r.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : r.getUnion ({ x, y, 1, 1 });

        return r;
    }

    int mlInkCount (const juce::Image& img, juce::Colour bg, juce::Rectangle<int> area)
    {
        int n = 0;

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                n += mlInked (img, x, y, bg) ? 1 : 0;

        return n;
    }

    /** Ink width of a single document painted at 400 x 120. */
    int mlInkWidth (const juce::String& md, MdProfile p)
    {
        const auto& t = tokensFor (Theme::light);
        MdLayout l;
        l.setTokens (t);
        l.setMarkdown (md, p);
        auto img = mlRender (l, 400, 120, t);
        return mlInk (img, t.panel, img.getBounds()).getWidth();
    }

    bool mlHasLinkBlue (const juce::Image& img, juce::Rectangle<int> area)
    {
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
            {
                const auto c = img.getPixelAt (x, y);

                if ((int) c.getBlue() > (int) c.getRed() + 50 && c.getAlpha() > 200)
                    return true;
            }

        return false;
    }

    /** Every block and inline kind in one document, so one pass reaches every layout branch. */
    const char* mlEverything =
        "# Heading\n\nPara with *em*, **strong**, `code`, ~~strike~~, [link](http://a.example) and a cite [1][2].\n\n"
        "> quoted *text*\n\n- one\n- two\n  - nested\n1. first\n2. second\n\n- [ ] open\n- [x] done\n\n---\n\n"
        "```cpp\nint x = 1;\n```\n\n| a | b |\n| - | - |\n| 1 | **2** |\n\n$$\nx = y\n$$\n";
}

struct MarkdownLayoutTests : juce::UnitTest
{
    MarkdownLayoutTests() : juce::UnitTest ("Markdown layout", "render") {}

    void runTest() override
    {
        const auto cm = MdProfile::commonMark;
        const auto tc = MdProfile::textContent;

        beginTest ("heights: a narrower width wraps to more lines, and a block has a sane line box");
        {
            juce::String words;

            for (int i = 0; i < 60; ++i)
                words << "word" << i << " ";

            const int h600 = mlHeight (words, cm, 600);
            const int h320 = mlHeight (words, cm, 320);
            expect (h600 > 0 && h320 > h600, "320 wide is taller than 600 wide: " + juce::String (h320) + " vs " + juce::String (h600));
            expect ((double) h320 / h600 > 1.4 && (double) h320 / h600 < 3.0, "the ratio follows the width: " + juce::String (h320) + " / " + juce::String (h600));

            // Line boxes (research 14): body 16 px at 1.5, heading 1.25, block quote 1.625.
            expectEquals (mlHeight ("a", cm), 24);
            expectEquals (mlHeight ("# H", cm), 20);
            expectEquals (mlHeight ("> a", cm), 26);
            expectEquals (mlHeight ("- a", cm), 24);
            expectEquals (mlHeight ("a `b` c", tc), 24);   // a mono span does not grow the line box
        }

        beginTest ("spacing (research 14): heading, paragraph, list, rule, quote and code margins");
        {
            const int hA = mlHeight ("a", cm), hB = hA;
            const int hH = mlHeight ("# H", cm);

            expectEquals (mlHeight ("a\n\nb", cm), hA + 18 + hB);                 // paragraph then paragraph: 18
            expectEquals (mlHeight ("# H\n\nP", cm), hH + 8 + hA);                 // heading then paragraph: 8
            expectEquals (mlHeight ("# H\n\n- a", cm), hH + 18 + mlHeight ("- a", cm)); // heading then anything else: 18
            expectEquals (mlHeight ("- a", cm), hA);                               // a one-line item is a line box
            expectEquals (mlHeight ("- a\n- b", cm), hA + 8 + hA);                 // list item gap 8
            expectEquals (mlHeight ("- a\n\nb", cm), mlHeight ("- a", cm) + 24 + hB);   // unordered list margin 24
            expectEquals (mlHeight ("1. a\n\nb", cm), mlHeight ("1. a", cm) + 20 + hB);  // ordered list margin 20

            const int hRule = mlHeight ("---", cm);
            expect (hRule >= 1 && hRule <= 3, "a rule is a hairline: " + juce::String (hRule));
            expectEquals (mlHeight ("a\n\n---\n\nb", cm), hA + 48 + hRule + 48 + hB);   // rule 48 above and below

            expectEquals (mlHeight ("> a", cm), 26);                               // first and last margins are 0
            expectEquals (mlHeight ("a\n\n> q\n\nb", cm), hA + 25 + 26 + 25 + hB);       // blockquote 25 above and below

            const int hCode = mlHeight ("```\nx\n```", cm);
            expect (hCode > 50, "a code block has 25 px padding top and bottom: " + juce::String (hCode));
            expectEquals (mlHeight ("a\n\n```\nx\n```\n\nb", cm), hA + 8 + hCode + 8 + hB);   // code margin 8
        }

        beginTest ("cache: a re-parse that changes only a later block lays out only that block");
        {
            MdLayout l;
            l.setMarkdown ("# Title\n\nfirst paragraph\n\nsecond paragraph", cm);
            l.heightFor (600);
            const int built = l.layoutsComputed();
            expectEquals (built, 3);

            l.setMarkdown ("# Title\n\nfirst paragraph\n\nsecond paragraph, now longer", cm);
            l.heightFor (600);
            expectEquals (l.layoutsComputed(), built + 1);   // only the last block

            l.heightFor (600);
            expectEquals (l.layoutsComputed(), built + 1);   // asking again costs nothing

            l.setMarkdown ("# Title\n\nfirst paragraph\n\nsecond paragraph, now longer", cm);
            l.heightFor (600);
            expectEquals (l.layoutsComputed(), built + 1);   // an identical re-parse costs nothing
        }

        beginTest ("cache: another width lays out again, going back is free, and the entries of dropped blocks are not kept");
        {
            MdLayout l;
            l.setMarkdown ("one\n\ntwo", cm);
            l.heightFor (600);
            expectEquals (l.layoutsComputed(), 2);
            l.heightFor (320);
            expectEquals (l.layoutsComputed(), 4);
            l.heightFor (600);
            expectEquals (l.layoutsComputed(), 4);

            l.setMarkdown ("one", cm);
            expect (l.cachedEntries() <= 2, "only the surviving block is kept (one per width): " + juce::String (l.cachedEntries()));
        }

        beginTest ("cache: dropThemeCache and a different token set empty it; the look follows the tokens");
        {
            MdLayout l;
            l.setTokens (tokensFor (Theme::light));
            l.setMarkdown ("hello *world* [x](http://a)", cm);
            const int h = l.heightFor (300);
            auto before = mlRender (l, 300, h, tokensFor (Theme::light));
            expectEquals (l.layoutsComputed(), 1);

            l.setTokens (tokensFor (Theme::light));   // the same tokens: nothing to rebuild
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 1);

            l.dropThemeCache();
            expectEquals (l.cachedEntries(), 0);
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 2);
            auto after = mlRender (l, 300, h, tokensFor (Theme::light));
            bool same = true;

            for (int y = 0; y < h && same; ++y)
                for (int x = 0; x < 300 && same; ++x)
                    same = before.getPixelAt (x, y) == after.getPixelAt (x, y);

            expect (same, "dropping the cache and laying out again paints the same pixels");

            l.setTokens (tokensFor (Theme::dark));
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 3);
            auto dark = mlRender (l, 300, h, tokensFor (Theme::dark));
            expect (dark.getPixelAt (1, 1) != before.getPixelAt (1, 1), "the dark tokens paint a dark ground");

            const auto& d = tokensFor (Theme::dark);
            expect (mlInkCount (dark, d.panel, dark.getBounds()) > 0, "and the text is still drawn in the dark ink");
        }

        beginTest ("linkAt: each link, across a wrap, answers with its destination; elsewhere nothing");
        {
            const auto& t = tokensFor (Theme::light);
            MdLayout l;
            l.setTokens (t);
            l.setMarkdown ("[alpha](http://a.example) and a very long stretch of plain words that will wrap before the end of the line, "
                           "then [beta gamma delta epsilon](http://b.example/path) and the rest.", cm);
            const int h = l.heightFor (220);
            auto img = mlRender (l, 220, h, t);   // painting places the layout the same way
            expect (mlHasLinkBlue (img, img.getBounds()), "links are drawn in the link token");

            const auto& links = l.links();
            expect (links.size() >= 3, "alpha, and beta..epsilon wraps onto two lines: " + juce::String ((int) links.size()));

            int alpha = 0, beta = 0;

            for (auto& k : links)
            {
                auto hit = l.linkAt (k.bounds.getCentre());
                expect (hit.has_value() && *hit == k.href, "the centre of each link rect answers with its href");
                alpha += k.href == "http://a.example" ? 1 : 0;
                beta += k.href == "http://b.example/path" ? 1 : 0;
            }

            expectEquals (alpha, 1);
            expect (beta >= 2, "the wrapped link has a rect per line");
            expect (! l.linkAt ({ 219.0f, (float) h - 1.0f }).has_value(), "the bottom right corner is plain text");
            expect (! l.linkAt ({ -5.0f, -5.0f }).has_value(), "outside the layout there is no link");
            expect (! l.linkAt ({ 100.0f, (float) h + 40.0f }).has_value(), "below the layout there is no link");
        }

        beginTest ("strike: a line is drawn through the middle of the run");
        {
            const auto& t = tokensFor (Theme::light);

            auto render = [&] (const juce::String& md)
            {
                MdLayout l;
                l.setTokens (t);
                l.setMarkdown (md, tc);
                return mlRender (l, 300, 60, t);
            };

            auto plain = render ("xxxxxxxx");
            auto struck = render ("~~xxxxxxxx~~");
            const auto bounds = mlInk (plain, t.panel, plain.getBounds());
            expect (! bounds.isEmpty(), "the plain run draws something");

            auto fullRow = [&] (const juce::Image& img) -> int
            {
                for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
                {
                    int n = 0;

                    for (int x = bounds.getX(); x < bounds.getRight(); ++x)
                        n += mlInked (img, x, y, t.panel) ? 1 : 0;

                    if (n == bounds.getWidth())
                        return y;
                }

                return -1;
            };

            expectEquals (fullRow (plain), -1);
            const int row = fullRow (struck);
            expect (row >= 0, "one row is inked across the whole run");

            if (row >= 0)
            {
                const float f = (float) (row - bounds.getY()) / (float) juce::jmax (1, bounds.getHeight() - 1);
                expect (f > 0.25f && f < 0.75f, "and it crosses the middle of the letters, at " + juce::String (f));
            }
        }

        beginTest ("math: the TeX source is shown in the monospaced font");
        {
            const int monoI = mlInkWidth ("$$\niiiiiiiiii\n$$", tc);
            const int monoW = mlInkWidth ("$$\nwwwwwwwwww\n$$", tc);
            const int propI = mlInkWidth ("iiiiiiiiii", tc);
            const int propW = mlInkWidth ("wwwwwwwwww", tc);
            expect (propW - propI > 40, "the proportional face tells i from w: " + juce::String (propI) + " vs " + juce::String (propW));
            expect (std::abs (monoW - monoI) < 12, "the monospaced face keeps one advance: " + juce::String (monoI) + " vs " + juce::String (monoW));

            const int codeI = mlInkWidth ("`iiiiiiiiii`", tc), codeW = mlInkWidth ("`wwwwwwwwww`", tc);
            expect (std::abs (codeW - codeI) < 12, "inline code is monospaced too: " + juce::String (codeI) + " vs " + juce::String (codeW));
        }

        beginTest ("task list: a read-only checkbox, ticked or empty, is drawn in the gutter");
        {
            const auto& t = tokensFor (Theme::light);
            MdLayout l;
            l.setTokens (t);
            l.setMarkdown ("- [ ] open\n\n- [x] done", tc);
            const int h = l.heightFor (300);
            auto img = mlRender (l, 300, h, t);
            const int rowH = mlHeight ("a", tc);
            const juce::Rectangle<int> open (0, 0, 20, rowH), done (0, rowH + 8, 20, rowH);
            const int nOpen = mlInkCount (img, t.panel, open), nDone = mlInkCount (img, t.panel, done);
            expect (nOpen > 6, "the empty box has an outline: " + juce::String (nOpen));
            expect (nDone > nOpen + 20, "the ticked box is filled and marked: " + juce::String (nDone) + " vs " + juce::String (nOpen));

            // a list item with no task has a bullet there, much smaller than a box
            MdLayout b;
            b.setTokens (t);
            b.setMarkdown ("- plain", tc);
            auto bi = mlRender (b, 300, rowH, t);
            expect (mlInkCount (bi, t.panel, { 0, 0, 20, rowH }) < nOpen, "a bullet is smaller than a box");
        }

        beginTest ("citation: [1][2] is drawn as one run in the link colour");
        {
            const auto& t = tokensFor (Theme::light);
            MdLayout l;
            l.setTokens (t);
            l.setMarkdown ("see [1][2]", tc);
            auto img = mlRender (l, 300, l.heightFor (300), t);
            expect (mlHasLinkBlue (img, img.getBounds()), "the citation uses the link token");
            expect (mlInkWidth ("see [1][2]", tc) > mlInkWidth ("see", tc) + 20, "and it takes room after the word");
        }

        beginTest ("inks: the view's ink and secondary ink are baked in, and a change of either empties the cache");
        {
            const auto& t = tokensFor (Theme::light);
            MdLayout l;
            l.setTokens (t, t.ink, t.secondaryInk);
            l.setMarkdown ("- item", cm);
            const int h = l.heightFor (300);
            auto base = mlRender (l, 300, h, t);
            expectEquals (l.layoutsComputed(), 1);

            l.setTokens (t, t.ink, t.secondaryInk);   // nothing changed
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 1);

            l.setTokens (t, t.accent, t.secondaryInk);   // a host look's text colour changed: same tokens, new ink
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 2);
            auto accent = mlRender (l, 300, h, t);
            bool differs = false;

            for (int y = 0; y < h && ! differs; ++y)
                for (int x = 20; x < 300 && ! differs; ++x)
                    differs = base.getPixelAt (x, y) != accent.getPixelAt (x, y);

            expect (differs, "the text is drawn in the ink the view passed");

            l.setTokens (t, t.accent, t.accent);   // secondary ink (the bullet) changed
            l.heightFor (300);
            expectEquals (l.layoutsComputed(), 3);
            auto both = mlRender (l, 300, h, t);
            bool bulletDiffers = false;

            for (int y = 0; y < h && ! bulletDiffers; ++y)
                for (int x = 0; x < 20 && ! bulletDiffers; ++x)
                    bulletDiffers = accent.getPixelAt (x, y) != both.getPixelAt (x, y);

            expect (bulletDiffers, "the list bullet follows the secondary ink");
        }

        beginTest ("code blocks: each one is reported with its rect, language and source; the fallback is clipped and can be switched off");
        {
            const auto& t = tokensFor (Theme::light);
            MdLayout l;
            l.setTokens (t);
            l.setMarkdown ("before\n\n```cpp\nint x = 1; // a very very very very long line that runs far past the right edge of the block\n```\n\n```\nplain\n```", cm);
            const int h = l.heightFor (200);
            const auto& cb = l.codeBlocks();
            expectEquals ((int) cb.size(), 2);

            if (cb.size() == 2)
            {
                expectEquals (cb[0].language, juce::String ("cpp"));
                expect (cb[0].source.startsWith ("int x = 1;"), "the source is the fence content");
                expectEquals (cb[1].language, juce::String ("text"));   // research 14, item 3: the default language
                expectEquals (cb[1].source, juce::String ("plain"));
                expectEquals (cb[0].bounds.getWidth(), 200.0f);
                expect (cb[0].bounds.getY() >= 24.0f && cb[1].bounds.getY() > cb[0].bounds.getBottom(), "placed in order below the paragraph");
                expect (cb[0].bounds.getHeight() > 50.0f, "the rect reserves the padded height");

                juce::Image img (juce::Image::ARGB, 400, h, true);
                {
                    juce::Graphics g (img);
                    g.fillAll (t.panel);
                    l.paint (g, { 0, 0, 200, h });
                }
                expectEquals (mlInkCount (img, t.panel, { 200, 0, 200, h }), 0);   // nothing past the block, even a long line

                const auto r = cb[0].bounds.toNearestInt();
                expect (mlInkCount (img, t.panel, r) > 100, "the fallback paints the block");

                l.setPaintCodeBlocks (false);
                juce::Image off (juce::Image::ARGB, 400, h, true);
                {
                    juce::Graphics g (off);
                    g.fillAll (t.panel);
                    l.paint (g, { 0, 0, 200, h });
                }
                expectEquals (mlInkCount (off, t.panel, r), 0);   // a view that overlays its own CodeBlock gets a clear rect
                expectEquals (l.heightFor (200), h);               // and the height is still reserved
            }
        }

        beginTest ("inline code: a chip is drawn behind the run, and only behind code");
        {
            const auto& t = tokensFor (Theme::light);

            auto render = [&] (const juce::String& md)
            {
                MdLayout l;
                l.setTokens (t);
                l.setMarkdown (md, tc);
                return mlRender (l, 300, 40, t);
            };

            auto chip = render ("`xxxxxxxx`");
            auto plain = render ("xxxxxxxx");
            const auto withChip = mlInk (chip, t.panel, chip.getBounds());
            const auto bare = mlInk (plain, t.panel, plain.getBounds());
            // The chip's 1 px border is inked, so its box shows in the bounds: taller than the letters by the padding above and below.
            expect (withChip.getHeight() > bare.getHeight() + 3, "the chip surrounds the letters: " + juce::String (withChip.getHeight()) + " vs " + juce::String (bare.getHeight()));
        }

        beginTest ("block quote: curly quotes open and close the text");
        {
            const auto& t = tokensFor (Theme::light);

            auto textInk = [&] (const juce::String& md)
            {
                MdLayout l;
                l.setTokens (t);
                l.setMarkdown (md, cm);
                auto img = mlRender (l, 300, 60, t);
                return mlInk (img, t.panel, { 20, 0, 280, 60 }).getWidth();   // right of the 4 px bar and the 16 px gap
            };

            const int plainEm = mlInkWidth ("*hi*", cm);   // the same italic text, no quotes
            expect (textInk ("> hi") > plainEm + 8, "an opening and a closing quote add width: " + juce::String (textInk ("> hi")) + " vs " + juce::String (plainEm));
        }

        beginTest ("cache: widths that are no longer in use are evicted (a resize drag does not grow it)");
        {
            MdLayout l;
            l.setMarkdown ("one\n\ntwo", cm);

            for (int w = 600; w > 300; w -= 7)
                l.heightFor (w);

            expect (l.cachedEntries() <= 4, "two blocks at the current and the previous width: " + juce::String (l.cachedEntries()));
            const int before = l.layoutsComputed();
            l.heightFor (306 + 7);   // the previous width (the drag ended at 306)
            expectEquals (l.layoutsComputed(), before);   // going back one step is free
        }

        beginTest ("every block and inline kind lays out and paints at any width, in every profile, on every prefix");
        {
            const auto& t = tokensFor (Theme::light);
            const juce::String doc (mlEverything);

            for (auto p : { MdProfile::commonMark, MdProfile::textContent, MdProfile::inlineOnly })
                for (int w : { 600, 320, 40, 1, 0, -20 })
                {
                    MdLayout l;
                    l.setTokens (t);
                    l.setMarkdown (doc, p);
                    const int h = l.heightFor (w);
                    expect (h >= 0, "height is never negative");
                    auto img = mlRender (l, 120, 60, t);
                    expect (img.isValid(), "paints");
                }

            MdLayout l;
            l.setTokens (t);
            const auto head = doc.substring (0, 170);

            for (int n = 0; n <= head.length(); ++n)
            {
                l.setMarkdown (head.substring (0, n), tc);
                const int h = l.heightFor (320);
                expect (h >= 0, "prefix " + juce::String (n));
                mlRender (l, 320, juce::jmax (1, h), t);
            }

            MdLayout whole;
            whole.setTokens (t);
            whole.setMarkdown (doc, tc);
            expect (whole.heightFor (600) > 300, "the whole document is tall: " + juce::String (whole.heightFor (600)));
        }
    }
};

static MarkdownLayoutTests markdownLayoutTests;
