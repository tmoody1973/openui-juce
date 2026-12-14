#include "Standard.h"
#include "Shared.h"
#include "ToneLabel.h"

#include <algorithm>
#include <cmath>
#include <set>

// TextContent, Label, InlineHeader, CardHeader (design 6.10): juce::Labels sized from the reference type scale.
//
// TYPE SCALE, from the pinned reference package @openuidev/react-ui 0.20.3,
// tools/export-library/node_modules/@openuidev/react-ui/dist/openui-defaults.css (`--openui-text-*`, all px;
// the shorthand is `weight size/line-height family`):
//
//      CSS variable                    weight  size   line-height   used by
//      --openui-text-body-sm            400    14 px   1.5          TextContent size "small"
//      --openui-text-body-default       400    16 px   1.5          TextContent "default"; Label; InlineHeader
//                                                                   description; CardHeader subtitle
//      --openui-text-body-lg            400    18 px   1.5          TextContent "large"
//      --openui-text-body-sm-heavy      560    14 px   1.5          TextContent "small-heavy"
//      --openui-text-body-default-heavy 560    16 px   1.5          InlineHeader heading
//      --openui-text-body-lg-heavy      560    18 px   1.5          TextContent "large-heavy"
//      --openui-text-heading-sm         600    18 px   1.25         CardHeader title
//      letter-spacing on all of them: -0.01em (heading-sm too); family "Inter", sans-serif.
//
// Which component uses which, from dist/styles/*.css: label.css (.openui-label: body-default),
// inlineHeader.css (heading body-default-heavy, description body-default, column gap --openui-space-3xs = 2 px),
// cardHeader.css (.openui-header: column, gap --openui-space-xs = 6 px, margin-bottom --openui-space-2xs = 4 px;
// title heading-sm; subtitle body-default), and genui-lib/TextContent/index.tsx (the size -> variable map).
// Space tokens: 3xs 2 px, 2xs 4 px, xs 6 px (dist/openui-defaults.css `--openui-space-*`).
//
// What JUCE cannot express, and what is done instead:
//   * Weights 560 and 600 (variable-font axes): a heavy style is JUCE's "Bold".
//   * Family "Inter": the default sans-serif; Inter is not bundled.
//   * line-height: juce::Label draws lines one font height apart. One line is centred in a box of
//     round(size * line-height) px (24, 27, 21, 23 px), like a CSS line box; extra lines are one font
//     height apart, not one line-height apart.
//   * letter-spacing -0.01em: Font::withExtraKerningFactor (-0.01), a fraction of JUCE's font height.
//   * Markdown (Task 2.4): TextContent is the full textContent profile and InlineHeader's heading and description the
//     inlineOnly profile (TextRun::useMarkdown). CardHeader stays plain text, as in the reference. Colours: the look's
//     text colour; the secondary ink for a description comes from the theme.

namespace openui::render
{
    namespace
    {
        //==========================================================================
        class TextContentComponent final : public TextBlock
        {
        public:
            TextContentComponent()  : TextBlock ({ textBodyDefault }, 0, 0)  { runs[0]->useMarkdown (markdown::MdProfile::textContent); }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                linkTargets (ctx);
                runs[0]->setStyle (textBodyStyle (textProp (p, "size")));
                runs[0]->setText (textProp (p, "text"));
                changed();
            }
        };

        class LabelComponent final : public TextBlock
        {
        public:
            LabelComponent()  : TextBlock ({ textBodyDefault }, 0, 0) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setText (textProp (p, "text"));
                changed();
            }
        };

        /** `if (!heading && !description) return null`; each part exists only when it has text. */
        class InlineHeaderComponent final : public TextBlock
        {
        public:
            InlineHeaderComponent()  : TextBlock ({ textBodyDefaultHeavy, textBodyDefault }, textSpace3xs, 0)
            {
                runs[0]->useMarkdown (markdown::MdProfile::inlineOnly);
                runs[1]->useMarkdown (markdown::MdProfile::inlineOnly);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                linkTargets (ctx);
                runs[0]->setText (textProp (p, "heading"));
                runs[1]->setText (textProp (p, "description"));
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();
                changed();
            }
        };

        /** The title row always exists (it is empty without a title); the subtitle only when given. */
        class CardHeaderComponent final : public TextBlock
        {
        public:
            CardHeaderComponent()  : TextBlock ({ textHeadingSm, textBodyDefault }, textSpaceXs, textSpace2xs) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                runs[0]->setText (textProp (p, "title"));
                runs[1]->setText (textProp (p, "subtitle"));
                runs[1]->present = runs[1]->text.isNotEmpty();
                changed();
            }
        };
    }

    void registerTextComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("TextContent", {}, [] { return std::make_unique<TextContentComponent>(); }));
        registry.add (standardComponent ("Label", {}, [] { return std::make_unique<LabelComponent>(); }));
        registry.add (standardComponent ("InlineHeader", {}, [] { return std::make_unique<InlineHeaderComponent>(); }));
        registry.add (standardComponent ("CardHeader", {}, [] { return std::make_unique<CardHeaderComponent>(); }));
    }
}
