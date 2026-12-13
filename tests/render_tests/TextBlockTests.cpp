#include "FormTestHarness.h"

#include <juce_gui_extra/juce_gui_extra.h>

using namespace openui;
using namespace openui::formtest;

// Milestone 4 task 2: Text, BoldText, CodeBlock (reference behaviour report sections 1 and 2).

namespace
{
    void tbCollectLabels (juce::Component& c, juce::Array<juce::Label*>& out)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* label = dynamic_cast<juce::Label*> (child))
                if (label->isVisible())
                    out.add (label);

            tbCollectLabels (*child, out);
        }
    }

    juce::Array<juce::Label*> tbLabels (juce::Component* c)
    {
        juce::Array<juce::Label*> labels;

        if (c != nullptr)
            tbCollectLabels (*c, labels);

        return labels;
    }

    /** The primary label's font height for `Text`/`BoldText` at `size`. */
    float tbPrimaryPoints (const juce::String& component, const char* size)
    {
        FmHarness h;
        h.load ("root = " + component + "(\"text\", \"Hi\", null, \"text\", \"" + size + "\")\n");
        const auto labels = tbLabels (h.at ("root"));
        return labels.size() == 1 ? labels[0]->getFont().getHeightInPoints() : -1.0f;
    }

    /** The colour of the subtext label of a metric Text with `subtext`. */
    juce::Colour tbSubtextColour (const juce::String& subtext, juce::Colour* primary = nullptr)
    {
        FmHarness h;
        h.load ("root = Text(\"text\", \"Total\", \"" + subtext + "\", \"metric\")\n");
        const auto labels = tbLabels (h.at ("root"));

        if (labels.size() != 2)
            return juce::Colours::transparentBlack;

        if (primary != nullptr)
            *primary = labels[0]->findColour (juce::Label::textColourId);

        return labels[1]->findColour (juce::Label::textColourId);
    }

    juce::CodeEditorComponent* tbEditor (FmHarness& h)
    {
        return fmFind<juce::CodeEditorComponent> (h.at ("root"));
    }

    juce::Button* tbCopyButton (FmHarness& h)
    {
        return fmFind<juce::Button> (h.at ("root"));
    }
}

struct TextBlockTests : juce::UnitTest
{
    TextBlockTests() : juce::UnitTest ("Text blocks", "render") {}

    void runTest() override
    {
        beginTest ("textShowsValueAndSubtext");
        {
            FmHarness h;
            h.load ("root = Text(\"text\", \"Heavy analog synths\", \"Retro Electro-Disco\")\n");
            const auto labels = tbLabels (h.at ("root"));
            expectEquals (labels.size(), 2);

            if (labels.size() == 2)
            {
                expectEquals (labels[0]->getText(), juce::String ("Heavy analog synths"));
                expectEquals (labels[1]->getText(), juce::String ("Retro Electro-Disco"));
                expect (labels[0]->getFont().getHeightInPoints() > labels[1]->getFont().getHeightInPoints(),
                        "the subtext is smaller than the value at the default size");
            }

            FmHarness plain;
            plain.load ("root = Text(\"text\", \"Only a value\")\n");
            expectEquals (tbLabels (plain.at ("root")).size(), 1, "no subtext, no second line");

            FmHarness numeric;
            numeric.load ("root = Text(\"number\", \"5\")\n");
            const auto shown = tbLabels (numeric.at ("root"));
            expectEquals (shown.size(), 1);

            if (shown.size() == 1)
                expectEquals (shown[0]->getText(), juce::String ("5"), "a number string shows as it is");

            FmHarness empty;
            empty.load ("root = Text(\"text\", \"\")\n");
            expectEquals (tbLabels (empty.at ("root")).size(), 0, "an empty value renders nothing");
        }

        beginTest ("boldTextUsesBoldFont");
        {
            FmHarness h;
            h.load ("root = BoldText(\"text\", \"$29.00\", \"per month\")\n");
            const auto labels = tbLabels (h.at ("root"));
            expectEquals (labels.size(), 2);

            if (labels.size() == 2)
            {
                expect (labels[0]->getFont().isBold(), "the value is heavy");
                expect (! labels[1]->getFont().isBold(), "the subtext is regular");
            }

            FmHarness text;
            text.load ("root = Text(\"text\", \"$29.00\")\n");
            const auto plain = tbLabels (text.at ("root"));
            expect (plain.size() == 1 && ! plain[0]->getFont().isBold(), "Text is never heavy");
        }

        beginTest ("sizesGrow");
        {
            // xs 14, sm 16, md 16, lg 18 in the reference (textBlock.css): sm and md share a style, so the rise is
            // strict across the three distinct steps and level between sm and md.
            for (const char* component : { "Text", "BoldText" })
            {
                const auto xs = tbPrimaryPoints (component, "xs");
                const auto sm = tbPrimaryPoints (component, "sm");
                const auto md = tbPrimaryPoints (component, "md");
                const auto lg = tbPrimaryPoints (component, "lg");
                expect (xs > 0.0f && xs < sm, juce::String (component) + ": xs is smaller than sm");
                expectWithinAbsoluteError (md, sm, 0.01f);
                expect (md < lg, juce::String (component) + ": md is smaller than lg");
            }
        }

        beginTest ("metricTone");
        {
            juce::Colour primary;
            const auto positive = tbSubtextColour ("+5%", &primary);
            const auto negative = tbSubtextColour ("-3");
            const auto neither = tbSubtextColour ("5");

            expect (positive != negative, "positive and negative differ");
            expect (positive != neither && negative != neither, "a subtext with no sign has no tone");
            expect (positive.getGreen() > positive.getRed(), "positive is green");
            expect (negative.getRed() > negative.getGreen(), "negative is red");
            expect (neither == theme::tokensFor (theme::Theme::light).secondaryInk, "no tone is the theme's secondaryInk token (m5-rulings.md Ruling 4, updated by Task 0.2)");
            expect (primary != positive && primary != negative, "the value line carries no tone");

            // The tone follows the subtext: a text subtext variant never tones, whatever the sign.
            FmHarness h;
            h.load ("root = Text(\"text\", \"Total\", \"+5%\", \"text\")\n");
            const auto labels = tbLabels (h.at ("root"));
            expect (labels.size() == 2 && labels[1]->findColour (juce::Label::textColourId) == neither,
                    "subtextVariant text has no tone");
        }

        beginTest ("codeBlockIsReadOnly");
        {
            FmHarness h;
            h.load ("root = CodeBlock(\"cpp\", \"int x = 1;\\nreturn x;\")\n");
            auto* editor = tbEditor (h);
            expect (editor != nullptr, "an editor");

            if (editor != nullptr)
            {
                expect (editor->isReadOnly(), "read only");
                const auto text = editor->getDocument().getAllContent();
                expectEquals (text, juce::String ("int x = 1;\nreturn x;"));
                editor->keyPressed (juce::KeyPress ('z', juce::ModifierKeys(), 'z'));
                editor->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                expectEquals (editor->getDocument().getAllContent(), text, "typing changes nothing");
                expect (h.panel.diagnostics().empty(), "no diagnostics");
            }
        }

        beginTest ("codeBlockCopy");
        {
            FmHarness h;
            h.load ("root = CodeBlock(\"lua\", \"print('hi')\")\n");
            juce::SystemClipboard::copyTextToClipboard ("sentinel");
            expect (tbCopyButton (h) != nullptr, "a copy button");
            fmClick (h, h.at ("root"));
            expectEquals (juce::SystemClipboard::getTextFromClipboard(), juce::String ("print('hi')"));
        }

        beginTest ("unknownLanguageIsPlain");
        {
            FmHarness h;
            h.load ("root = CodeBlock(\"klingon\", \"qapla'\")\n");
            auto* editor = tbEditor (h);
            expect (editor != nullptr, "an editor");

            if (editor != nullptr)
            {
                expectEquals (editor->getColourScheme().types.size(), 0, "no tokeniser, no token colours");
                expectEquals (editor->getDocument().getAllContent(), juce::String ("qapla'"));
            }

            expect (h.panel.diagnostics().empty(), "no diagnostic");

            FmHarness known;
            known.load ("root = CodeBlock(\"C++\", \"int x;\")\n");
            auto* highlighted = tbEditor (known);
            expect (highlighted != nullptr && highlighted->getColourScheme().types.size() > 0, "C++ is highlighted");
        }

        beginTest ("codeBlockKeepsItsTextWhenTheLanguageChanges");
        {
            FmHarness h;
            h.load ("root = CodeBlock(\"cpp\", \"int x;\")\n");
            h.patch ("root = CodeBlock(\"klingon\", \"int y;\")\n");
            auto* editor = tbEditor (h);
            expect (editor != nullptr, "an editor after the language changed");

            if (editor != nullptr)
            {
                expectEquals (editor->getDocument().getAllContent(), juce::String ("int y;"));
                expectEquals (editor->getColourScheme().types.size(), 0);
            }
        }
    }
};

static TextBlockTests textBlockTests;
