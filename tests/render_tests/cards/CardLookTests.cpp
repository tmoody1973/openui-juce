#include "../FormTestHarness.h"
#include <openui_juce/components/cards/CardBlockLayout.h>
#include <openui_juce/components/ToneLabel.h>

using namespace openui;
using namespace openui::formtest;
using openui::render::cards::CardItemView;

// The reference's remaining card looks (Task 3.6 fix round 2, m5-rulings-cards.md Ruling 11): the Visual gradient over a plain background, the
// Tag restyle over an image, the 2 px backdrop blur under it, the hover scale and zoom, and the resting shadows. All offscreen.

namespace
{
    juce::Image clRender (juce::Component& c)
    {
        juce::Image img (juce::Image::ARGB, std::max (1, c.getWidth()), std::max (1, c.getHeight()), true);
        juce::Graphics g (img);
        c.paintEntireComponent (g, false);
        return img;
    }

    bool clNear (juce::Colour a, juce::Colour b, int tolerance = 2)
    {
        return std::abs (a.getRed() - b.getRed()) <= tolerance && std::abs (a.getGreen() - b.getGreen()) <= tolerance
            && std::abs (a.getBlue() - b.getBlue()) <= tolerance && std::abs (a.getAlpha() - b.getAlpha()) <= tolerance;
    }

    render::RenderedComponent* clSized (FmHarness& h, const juce::String& name, int width)
    {
        auto* r = dynamic_cast<render::RenderedComponent*> (h.at (name));

        if (r != nullptr)
            r->setSize (width, r->getPreferredHeight (width));

        return r;
    }

    void clHover (juce::Component& c, bool inside)
    {
        const juce::Point<float> at { 5.0f, 5.0f };
        const auto now = juce::Time::getCurrentTime();
        juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false);

        if (inside)  c.mouseEnter (e);
        else         c.mouseExit (e);
    }

    /** Vertical stripes of red and blue, 30 source pixels wide: on the 320 px card a 640 px picture is halved, so the stripes are 15 px and
        their edges (x = 15, 30, 45 ...) are sharp to about a pixel. The first edge falls in the Tag's 6 px left padding (x = 12 to 18). */
    render::ImageLoader::Fetch clStripes()
    {
        juce::Image image (juce::Image::RGB, 640, 560, true);

        for (int x = 0; x < 640; ++x)
            for (int y = 0; y < 560; ++y)
                image.setPixelAt (x, y, (x / 30) % 2 == 0 ? juce::Colour (0xffff0000) : juce::Colour (0xff0000ff));

        juce::MemoryOutputStream out;
        juce::PNGImageFormat().writeImageToStream (image, out);
        return [png = out.getMemoryBlock()] (const juce::URL&) { return std::optional<juce::MemoryBlock> (png); };
    }

    const juce::String clVisualPlain = "root = VisualCardBlock([v0])\nv0 = VisualCardItem(BoldText(\"text\", \"One\"), \"v0\")\n";
    const juce::String clVisualPhoto = "root = VisualCardBlock([v0])\n"
                                       "v0 = VisualCardItem(BoldText(\"text\", \"One\"), \"v0\", \"https://example.test/a.png\", Tag(\"Travel\", null, \"sm\"), \"x\")\n";
    const juce::String clVisualPhotoNoTag = "root = VisualCardBlock([v0])\n"
                                            "v0 = VisualCardItem(BoldText(\"text\", \"One\"), \"v0\", \"https://example.test/a.png\", null, \"x\")\n";
}

struct CardLookTests : juce::UnitTest
{
    CardLookTests() : juce::UnitTest ("CardLook", "render") {}

    void runTest() override
    {
        beginTest ("visualGradientOverPlainBackground");
        {
            FmHarness h;
            h.load (clVisualPlain);
            auto* v = clSized (h, "v0", 320);
            expect (v != nullptr);

            if (v != nullptr)
            {
                const auto& t = theme::themeOf (h.panel);
                const auto img = clRender (*v);
                const int y = 270;   // below the body panel, so only the card and its gradient show
                const float alpha = 0.12f + (0.56f - 0.12f) * ((float) y + 0.5f) / (float) v->getHeight();
                expect (clNear (img.getPixelAt (160, 30), t.panel.overlaidWith (t.display.withAlpha (0.12f + (0.56f - 0.12f) * 30.5f / (float) v->getHeight()))),
                        "the gradient darkens the plain card near the top (visualCardBlock.css ::after is unconditional)");
                expect (clNear (img.getPixelAt (6, y), t.panel.overlaidWith (t.display.withAlpha (alpha))), "and by 0.56 at the bottom");
            }
        }

        beginTest ("tagOverImageIsADarkPillWithLightText");
        {
            for (const bool context : { false, true })
            {
                FmHarness with, without;
                with.panel.setImageFetcher (fmCannedImages());
                without.panel.setImageFetcher (fmCannedImages());

                if (context)
                {
                    with.load ("root = ContextCardBlock([a])\na = ContextCardItem(\"a\", Tag(\"New\", null, \"lg\"), \"\", null, \"https://example.test/a.png\", \"x\")\n");
                    without.load ("root = ContextCardBlock([a])\na = ContextCardItem(\"a\", \"\", \"\", null, \"https://example.test/a.png\", \"x\")\n");
                }
                else
                {
                    with.load (clVisualPhoto);
                    without.load (clVisualPhotoNoTag);
                }

                fmPump (200);
                auto* a = clSized (with, "a", 320);
                auto* b = clSized (without, "a", 320);

                if (context)
                {
                    expect (a != nullptr && b != nullptr);
                }
                else
                {
                    a = clSized (with, "v0", 320);
                    b = clSized (without, "v0", 320);
                    expect (a != nullptr && b != nullptr);
                }

                if (a == nullptr || b == nullptr)
                    continue;

                const auto name = context ? "Context" : "Visual";
                auto* pill = dynamic_cast<render::RenderedComponent*> (with.at (context ? "a/title" : "v0/tag"));
                expect (pill != nullptr, juce::String (name) + ": the Tag mounts");

                if (pill == nullptr)
                    continue;

                const auto& t = theme::themeOf (with.panel);
                const auto bounds = pill->getBoundsInParent();
                expectEquals (bounds.getHeight(), 24, juce::String (name) + ": size sm (the reference forces it over an image)");
                const auto imgWith = clRender (*a), imgWithout = clRender (*b);
                const int px = bounds.getX() + 2, py = bounds.getY() + 12;   // inside the pill, left of the text (6 px padding)
                expect (clNear (imgWith.getPixelAt (px, py), imgWithout.getPixelAt (px, py).overlaidWith (t.display.withAlpha (0.4f))),
                        juce::String (name) + ": the pill is rgba(0,0,0,.4) in tokens: display at 0.4");

                float brightest = 0.0f;

                for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
                    for (int x = bounds.getX() + 6; x < bounds.getRight() - 6; ++x)
                        brightest = std::max (brightest, imgWith.getPixelAt (x, y).getBrightness());

                expect (brightest > t.displayInk.getBrightness() - 0.15f, juce::String (name) + ": the text is the light ink (displayInk), not the neutral tone's");
            }
        }

        beginTest ("tagOverPlainContextCardKeepsItsOwnLook");
        {
            FmHarness h;
            h.load ("root = ContextCardBlock([a])\na = ContextCardItem(\"a\", Tag(\"New\", null, \"lg\"), \"Body\")\n");
            auto* pill = h.at ("a/title");
            expect (pill != nullptr && pill->getHeight() == 36, "no image: the Tag keeps the size the model wrote");
        }

        beginTest ("backdropBlurUnderTheTag");
        {
            FmHarness sharp, blurred;
            sharp.panel.setImageFetcher (clStripes());
            blurred.panel.setImageFetcher (clStripes());
            sharp.load (clVisualPhotoNoTag);
            blurred.load (clVisualPhoto);
            fmPump (200);
            auto* a = clSized (sharp, "v0", 320);
            auto* b = clSized (blurred, "v0", 320);
            expect (a != nullptr && b != nullptr);

            if (a != nullptr && b != nullptr)
            {
                const auto& t = theme::themeOf (blurred.panel);
                auto* pill = blurred.at ("v0/tag");
                expect (pill != nullptr);

                if (pill != nullptr)
                {
                    const auto bounds = pill->getBoundsInParent();
                    const auto imgSharp = clRender (*a), imgBlur = clRender (*b);
                    int moved = 0;

                    // The blur reaches about 4 px either side of the edge at x = 15: the padding pixels 13, 14, 16 and 17 are inside the pill.
                    for (const int x : { 13, 14, 16, 17 })
                    {
                        const int y = bounds.getY() + 12;
                        expect (x >= bounds.getX() + 1 && x < bounds.getX() + 6, "the probe is in the pill's padding, clear of the text");
                        const auto sharpPill = imgSharp.getPixelAt (x, y).overlaidWith (t.display.withAlpha (0.4f));

                        if (! clNear (imgBlur.getPixelAt (x, y), sharpPill, 6))
                            ++moved;
                    }

                    expectEquals (moved, 4, "next to a colour edge the pill shows the 2 px blurred backdrop, not the sharp one");
                    const int farX = bounds.getX() + 1;   // x = 13 is 2 px from the edge; there is no pixel of the pill far from every edge, so also pin the colours
                    expect (imgBlur.getPixelAt (farX, bounds.getY() + 12).getRed() > imgBlur.getPixelAt (17, bounds.getY() + 12).getRed(),
                            "the red side stays redder than the blue side after the blur");
                }
            }
        }

        beginTest ("hoverScalesClickableCardsOnly");
        {
            for (const auto& program : { juce::String ("root = ContextCardBlock([a], \"grid\", true, @ToAssistant(\"x\"))\na = ContextCardItem(\"a\", \"T\", \"B\")\n"),
                                         juce::String ("root = CompositeCardBlock([a], \"grid\", true, @ToAssistant(\"x\"))\na = CompositeCardItem(\"a\", Text(\"text\", \"H\"))\n"),
                                         juce::String ("root = VisualCardBlock([a], \"grid\", true, @ToAssistant(\"x\"))\na = VisualCardItem(BoldText(\"text\", \"One\"), \"a\")\n"),
                                         juce::String ("root = SnippetCardBlock([a], \"grid\", true, @ToAssistant(\"x\"))\n"
                                                       "a = SnippetCardItem(\"a\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\", \"S\"), Text(\"number\", \"1\"))\n"),
                                         juce::String ("root = OverviewCardBlock([a], \"grid\", true, @ToAssistant(\"x\"))\n"
                                                       "a = OverviewCardItem(\"a\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\"), MetricIndicatorInline(\"1\", \"vs\"))\n") })
            {
                FmHarness h;
                h.load (program);
                auto* a = clSized (h, "a", 320);
                expect (a != nullptr);

                if (a == nullptr)
                    continue;

                expect (a->getTransform().isIdentity(), "at rest: no transform");
                clHover (*a, true);
                const auto scaled = a->getTransform();
                expect (std::abs (scaled.mat00 - 0.995f) < 1.0e-4f && std::abs (scaled.mat11 - 0.995f) < 1.0e-4f, "hovered: scale(0.995)");
                clHover (*a, false);
                expect (a->getTransform().isIdentity(), "left: back to no transform");
            }

            FmHarness stat;
            stat.load ("root = CompositeCardBlock([a])\na = CompositeCardItem(\"a\", Text(\"text\", \"H\"))\n");

            if (auto* a = stat.at ("a"))
            {
                clHover (*a, true);
                expect (a->getTransform().isIdentity(), "a static card does not scale");
            }
        }

        beginTest ("visualImageZoomsOnHover");
        {
            FmHarness h;
            h.panel.setImageFetcher (fmCannedImages());
            h.load ("root = VisualCardBlock([v0], \"grid\", true, @ToAssistant(\"x\"))\nv0 = VisualCardItem(BoldText(\"text\", \"One\"), \"v0\", \"https://example.test/a.png\", null, \"x\")\n");
            fmPump (200);

            if (auto* v = dynamic_cast<CardItemView*> (h.at ("v0")))
            {
                expect (std::abs (v->coverScale() - 1.0f) < 1.0e-4f, "at rest: the image is not zoomed");
                clHover (*h.at ("v0"), true);
                expect (std::abs (v->coverScale() - 1.04f) < 1.0e-4f, "hovered: scale(1.04) (--clickable:hover::before)");
                clHover (*h.at ("v0"), false);
                expect (std::abs (v->coverScale() - 1.0f) < 1.0e-4f);
            }
            else
            {
                expect (false, "the card exists");
            }
        }

        beginTest ("restingShadowsOnClickableCardsOnly");
        {
            const auto program = [] (const juce::String& block, const juce::String& item, bool clickable)
            {
                return "root = " + block + "([a, b]" + (clickable ? ", \"grid\", true, @ToAssistant(\"x\"))\n" : ")\n") + item;
            };

            const juce::String compItems = "a = CompositeCardItem(\"a\", Text(\"text\", \"H\"))\nb = CompositeCardItem(\"b\", Text(\"text\", \"H\"))\n";
            const juce::String visItems = "a = VisualCardItem(BoldText(\"text\", \"One\"), \"a\")\nb = VisualCardItem(BoldText(\"text\", \"Two\"), \"b\")\n";
            const juce::String ctxItems = "a = ContextCardItem(\"a\", \"T\", \"B\")\nb = ContextCardItem(\"b\", \"T\", \"B\")\n";
            // snippetCardBlock.css .openui-value-card--clickable { box-shadow: var(--openui-shadow-s) }; overviewCardBlock.css .openui-overview-card--clickable { box-shadow: var(--openui-shadow-m) }
            const juce::String snipItems = "a = SnippetCardItem(\"a\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\", \"S\"), Text(\"number\", \"1\"))\n"
                                           "b = SnippetCardItem(\"b\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\", \"S\"), Text(\"number\", \"2\"))\n";
            const juce::String overItems = "a = OverviewCardItem(\"a\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\"), MetricIndicatorInline(\"1\", \"u\"))\n"
                                           "b = OverviewCardItem(\"b\", IconText(Icon(\"star\"), \"neutral\", \"m\", \"T\"), MetricIndicatorInline(\"2\", \"u\"))\n";

            for (const auto& [block, items, expectShadow] : { std::tuple<juce::String, juce::String, bool> { "CompositeCardBlock", compItems, true },
                                                              std::tuple<juce::String, juce::String, bool> { "VisualCardBlock", visItems, true },
                                                              std::tuple<juce::String, juce::String, bool> { "ContextCardBlock", ctxItems, false },
                                                              std::tuple<juce::String, juce::String, bool> { "SnippetCardBlock", snipItems, true },
                                                              std::tuple<juce::String, juce::String, bool> { "OverviewCardBlock", overItems, true } })
            {
                FmHarness live, stat;
                live.load (program (block, items, true));
                stat.load (program (block, items, false));
                auto* lb = clSized (live, "root", 320);
                auto* sb = clSized (stat, "root", 320);
                expect (lb != nullptr && sb != nullptr);

                if (lb == nullptr || sb == nullptr)
                    continue;

                auto* a = live.at ("a");
                const int below = a->getBottom() + 1;   // in the 12 px gap under the first card
                const auto lit = clRender (*lb).getPixelAt (a->getX() + a->getWidth() / 2, below);
                const auto quiet = clRender (*sb).getPixelAt (a->getX() + a->getWidth() / 2, below);
                expect (quiet.getAlpha() == 0, block + ": a static card casts nothing");
                expect ((lit.getAlpha() > 0) == expectShadow, block + (expectShadow ? ": a clickable card casts its resting shadow" : ": no resting shadow"));

                if (expectShadow)
                {
                    clHover (*a, true);
                    expectEquals ((int) clRender (*lb).getPixelAt (a->getX() + a->getWidth() / 2, below).getAlpha(), 0, block + ": hover removes the shadow (box-shadow: none)");
                }
            }
        }

        beginTest ("restingShadowHelperReadsTheCitedAlphasThroughTheTheme");
        {
            // openui-defaults.css line 1: shadow-s .02/.04 light, .06/.10 dark; shadow-m .025/.05 light, .08/.12 dark; high contrast none.
            const float sLight[] { 0.02f, 0.04f }, sDark[] { 0.06f, 0.10f }, mLight[] { 0.025f, 0.05f }, mDark[] { 0.08f, 0.12f };

            for (int i = 0; i < 2; ++i)
            {
                const auto& lt = theme::tokensFor (theme::Theme::light);
                const auto& dk = theme::tokensFor (theme::Theme::dark);
                const auto& hc = theme::tokensFor (theme::Theme::highContrast);
                expectWithinAbsoluteError (render::restingShadowAlpha (render::ShadowSize::small, i, lt), sLight[i], 1e-6f);
                expectWithinAbsoluteError (render::restingShadowAlpha (render::ShadowSize::small, i, dk), sDark[i], 1e-6f);
                expectWithinAbsoluteError (render::restingShadowAlpha (render::ShadowSize::medium, i, lt), mLight[i], 1e-6f);
                expectWithinAbsoluteError (render::restingShadowAlpha (render::ShadowSize::medium, i, dk), mDark[i], 1e-6f);
                expectEquals (render::restingShadowAlpha (render::ShadowSize::small, i, hc), 0.0f, "high contrast: no shadow");
                expectEquals (render::restingShadowAlpha (render::ShadowSize::medium, i, hc), 0.0f, "high contrast: no shadow");
            }

            const auto drawn = [] (theme::Theme th, render::ShadowSize size)
            {
                juce::Image image (juce::Image::ARGB, 80, 80, true);
                juce::Graphics g (image);
                render::paintRestingShadow (g, juce::Rectangle<float> (20.0f, 20.0f, 40.0f, 30.0f), 4.0f, size, theme::tokensFor (th));
                return image.getPixelAt (40, 51).getAlpha();   // just under the box, where the offset layers fall
            };

            for (const auto size : { render::ShadowSize::small, render::ShadowSize::medium })
            {
                expect (drawn (theme::Theme::light, size) > 0, "light draws a shadow");
                expect (drawn (theme::Theme::dark, size) > drawn (theme::Theme::light, size), "the dark set is stronger");
                expectEquals ((int) drawn (theme::Theme::highContrast, size), 0, "high contrast draws nothing");
            }

            auto flat = theme::tokensFor (theme::Theme::light);
            flat.shadowScale = 0.0f;   // the one place to flatten every shadow
            juce::Image image (juce::Image::ARGB, 80, 80, true);
            juce::Graphics g (image);
            render::paintRestingShadow (g, juce::Rectangle<float> (20.0f, 20.0f, 40.0f, 30.0f), 4.0f, render::ShadowSize::medium, flat);
            expectEquals ((int) image.getPixelAt (40, 51).getAlpha(), 0, "shadowScale 0 flattens it");
        }

        beginTest ("contextImageVariantFollowsTheSourceNotTheDecode");
        {
            // contextCardBlock.tsx: `variant = backgroundImage ? "image" : bgColor`. The ink, the overlay and the Tag follow the source alone, so a
            // picture that never answers, or fails, still gets white ink on the overlay (never a dark title beside a dark pill on a light panel).
            for (const bool fails : { false, true })
                for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast })
                {
                    const auto what = juce::String (fails ? "fails" : "never answers") + " / " + theme::folderName (th) + ": ";
                    auto release = std::make_shared<std::atomic<bool>> (false);
                    FmHarness h;
                    h.panel.setTheme (th);
                    h.panel.setImageFetcher ([release, fails] (const juce::URL&) -> std::optional<juce::MemoryBlock>
                    {
                        while (! fails && ! release->load())
                            juce::Thread::sleep (5);   // a server that never answers (the test lets go at the end)

                        return std::nullopt;
                    });
                    h.load ("root = ContextCardBlock([a])\na = ContextCardItem(\"a\", \"Title\", \"Body text\", null, \"https://example.test/a.png\", \"x\")\n");
                    fmPump (fails ? 200 : 40);
                    auto* a = clSized (h, "a", 320);
                    expect (a != nullptr, what + "the card is built");

                    if (a != nullptr)
                    {
                        const auto& t = theme::tokensFor (th);
                        std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
                        {
                            if (auto* label = dynamic_cast<openui::render::ToneLabel*> (&c))
                            {
                                const auto ink = label->findColour (juce::Label::textColourId);

                                if (label->getText() == "Title")
                                    expect (clNear (ink, t.highContrast ? t.displayInk : t.displayInk.withMultipliedAlpha (0.6f)), what + "the title is display ink");
                                else if (label->getText() == "Body text")
                                    expect (clNear (ink, t.displayInk), what + "the body is display ink");
                            }

                            for (auto* child : c.getChildren())
                                visit (*child);
                        };
                        visit (*a);

                        const auto pixel = clRender (*a).getPixelAt (a->getWidth() - 20, a->getHeight() / 2);
                        expect (clNear (pixel, t.display), what + "the placeholder ground is the theme's display colour under the overlay, not the panel");
                        expect (fmContrast (t.displayInk, pixel) >= (t.highContrast ? 7.0 : 4.5), what + "the ink reads on the placeholder");
                    }

                    release->store (true);
                }
        }

        beginTest ("overlayFollowsThemeBrightnessNotPointerIdentity");
        {
            for (const auto th : { theme::Theme::light, theme::Theme::dark, theme::Theme::highContrast })
            {
                FmHarness h;
                h.panel.setImageFetcher (fmCannedImages());
                h.panel.setTheme (th);
                h.load ("root = ContextCardBlock([a])\na = ContextCardItem(\"a\", \"Alpha\", \"Body\", null, \"https://example.test/a.png\", \"x\")\n");
                fmPump (200);
                const auto& tk = theme::themeOf (h.panel);
                const auto png = fmPng();
                const auto base = juce::ImageFileFormat::loadFrom (png.getData(), png.getSize()).getPixelAt (0, 0);
                auto* a = clSized (h, "a", 280);

                if (a != nullptr)
                {
                    const bool dark = tk.ground.getPerceivedBrightness() < 0.5f;
                    expect (clNear (clRender (*a).getPixelAt (5, a->getHeight() / 2), base.overlaidWith (tk.display.withAlpha (dark ? 0.6f : 0.5f))),
                            "the overlay is 0.6 on a dark ground and 0.5 on a light one (the reference's 0.4, raised to carry the title's 4.5:1), chosen from the ground's brightness");
                }
            }
        }
    }
};

static CardLookTests cardLookTests;
