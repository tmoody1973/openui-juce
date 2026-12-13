#include "Standard.h"

#include <juce_gui_extra/juce_gui_extra.h>

// Text, BoldText and CodeBlock (Milestone 4, task 2). Reference behaviour: docs/plans/research/m4-reference-behaviour.md
// sections 1 and 2; sizes from the pinned package's dist/styles/textBlock.css (the same file the Milestone 3 type
// scale in TextComponents.cpp came from). Text and BoldText reuse that file's TextBlock (one to two styled Labels in
// a column; the unity build lists TextComponents.cpp first).
//
// TEXT / BOLDTEXT sizes (textBlock.css, `--size-*` rules; `variant "number"` only swaps the font for a tabular one,
// which JUCE cannot select, so it changes nothing here):
//
//      size   value        subtext (when there is one)
//      xs     14 px        14 px
//      sm     16 px        14 px     (the default)
//      md     16 px        16 px
//      lg     18 px        16 px
//
// sm and md share a value style in the reference (there is no `--size-md` rule for the plain text block), so the value
// grows xs < sm = md < lg. BoldText's value is the heavy weight. With a subtext the gap between the lines is 0; the
// subtext is the secondary colour (the primary colour at 60%, `--openui-text-neutral-secondary`); a `metric` subtext
// that starts with `+` is the success colour and one that starts with `-` the danger colour (genui-lib/Text L9-17).
//
// CODEBLOCK: a read-only juce::CodeEditorComponent, always dark (the reference uses Prism's vscDarkPlus whatever
// the theme). JUCE ships three tokenisers, so only those languages are highlighted: C and C++ (cpp, c++, cxx, cc,
// c, h, hpp, hxx), Lua (lua) and XML (xml, html, svg); any other language name is shown as plain text, no diagnostic
// (the reference's plain fallback). The copy button copies `codeString`; its icon becomes check-check for 1000 ms.
// Not done: the reference's hover fade of the button and the editor's 0.5rem corner radius.

namespace openui::render
{
    namespace
    {
        //======================================================================
        constexpr juce::uint32 tbSuccessArgb = 0xff166534;   // --openui-text-success-primary (light theme)
        constexpr juce::uint32 tbDangerArgb  = 0xffb91c1c;   // --openui-text-danger-primary (light theme)
        constexpr float tbSecondaryAlpha = 0.6f;             // --openui-text-neutral-secondary

        int tbSizeIndex (const juce::String& size)
        {
            if (size == "xs") return 0;
            if (size == "md") return 2;
            if (size == "lg") return 3;

            return 1;   // "sm", unset or unknown: the reference's default
        }

        constexpr float tbValuePixels[]   = { 14.0f, 16.0f, 16.0f, 18.0f };
        constexpr float tbSubtextPixels[] = { 14.0f, 14.0f, 16.0f, 16.0f };

        /** Text (`heavy` false) and BoldText (`heavy` true): a value and an optional subtext. */
        class TbValueText final : public TextBlock
        {
        public:
            explicit TbValueText (bool heavyValue)
                : TextBlock ({ textBodyDefault, textBodySm }, 0, 0), heavy (heavyValue) {}

            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto size = tbSizeIndex (textProp (p, "size"));
                const TextStyle valueStyle { tbValuePixels[size], heavy, 1.5f };
                const TextStyle subtextStyle { tbSubtextPixels[size], false, 1.5f };

                if (! runs[0]->hasStyle (valueStyle))   runs[0]->setStyle (valueStyle);
                if (! runs[1]->hasStyle (subtextStyle)) runs[1]->setStyle (subtextStyle);

                const auto subtext = textProp (p, "subtext");
                runs[0]->setText (textProp (p, "value"));
                runs[1]->setText (subtext);
                runs[0]->present = runs[0]->text.isNotEmpty();
                runs[1]->present = runs[1]->text.isNotEmpty();

                // Tone: the sign test is on the string's first character, and only for a metric subtext.
                const bool metric = textProp (p, "subtextVariant") == "metric";

                if (metric && subtext.startsWithChar ('+'))      runs[1]->label.setTone (juce::Colour (tbSuccessArgb));
                else if (metric && subtext.startsWithChar ('-')) runs[1]->label.setTone (juce::Colour (tbDangerArgb));
                else                                             runs[1]->label.setTone (std::nullopt, tbSecondaryAlpha);
                changed();
            }

        private:
            bool heavy;
        };

        //======================================================================
        enum class TbLanguage { plain, cpp, lua, xml };

        TbLanguage tbLanguageFor (const juce::String& name)
        {
            const auto n = name.trim().toLowerCase();

            if (n == "cpp" || n == "c++" || n == "cxx" || n == "cc" || n == "c" || n == "h" || n == "hpp" || n == "hxx")
                return TbLanguage::cpp;

            if (n == "lua")
                return TbLanguage::lua;

            if (n == "xml" || n == "html" || n == "svg")
                return TbLanguage::xml;

            return TbLanguage::plain;
        }

        std::unique_ptr<juce::CodeTokeniser> tbMakeTokeniser (TbLanguage language)
        {
            switch (language)
            {
                case TbLanguage::cpp:   return std::make_unique<juce::CPlusPlusCodeTokeniser>();
                case TbLanguage::lua:   return std::make_unique<juce::LuaTokeniser>();
                case TbLanguage::xml:   return std::make_unique<juce::XmlTokeniser>();
                case TbLanguage::plain: break;
            }

            return nullptr;
        }

        /** vscDarkPlus colours by the token type names JUCE's three tokenisers use. */
        juce::Colour tbTokenColour (const juce::String& type)
        {
            if (type == "Comment")           return juce::Colour (0xff6a9955);
            if (type == "Keyword")           return juce::Colour (0xff569cd6);
            if (type == "String")            return juce::Colour (0xffce9178);
            if (type == "Integer" || type == "Float") return juce::Colour (0xffb5cea8);
            if (type == "Preprocessor Text") return juce::Colour (0xffc586c0);
            if (type == "Error")             return juce::Colour (0xfff44747);

            return juce::Colour (0xffd4d4d4);   // Operator, Identifier, Bracket, Punctuation
        }

        constexpr juce::uint32 tbEditorBackgroundArgb = 0xff1e1e1e;
        constexpr juce::uint32 tbEditorTextArgb = 0xffd4d4d4;
        constexpr int tbCopyButtonSize = 28, tbCopyButtonInset = 8, tbCopiedMs = 1000;   // 0.5rem
        constexpr float tbCodeFontPixels = 14.0f;                                        // --openui-text-code-default

        class TbCodeBlock final : public RenderedComponent, private juce::Timer
        {
        public:
            TbCodeBlock()  : copyButton ("copy", juce::DrawableButton::ImageFitted)
            {
                copyButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
                copyButton.setTitle ("Copy");
                copyButton.onClick = [this] { copy(); };
                showCopyIcon (false);
                addAndMakeVisible (copyButton);
                rebuildEditor (TbLanguage::plain);
            }

            ~TbCodeBlock() override
            {
                stopTimer();
                editor.reset();   // before the tokeniser it points at
            }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto language = tbLanguageFor (lang::toJsString (p.props["language"]));
                code = lang::toJsString (p.props["codeString"]);

                if (language != shownLanguage)
                    rebuildEditor (language);

                if (document.getAllContent() != code)
                    document.replaceAllContent (code);

                invalidatePreferredSize();
            }

            void resized() override
            {
                editor->setBounds (getLocalBounds());
                copyButton.setBounds (getWidth() - tbCopyButtonInset - tbCopyButtonSize, tbCopyButtonInset,
                                      tbCopyButtonSize, tbCopyButtonSize);
            }

            int getPreferredHeight (int width) override
            {
                int longest = 0;

                for (int i = 0; i < document.getNumLines(); ++i)
                    longest = std::max (longest, document.getLine (i).length());

                const bool scrolls = (float) longest * editor->getCharWidth() > (float) std::max (1, width);
                return std::max (1, document.getNumLines()) * editor->getLineHeight() + (scrolls ? scrollbarHeight : 0);
            }

            int getPreferredWidth (int maxWidth) override  { return maxWidth; }

        private:
            static constexpr int scrollbarHeight = 16;   // juce::CodeEditorComponent's default scrollbar thickness

            void rebuildEditor (TbLanguage language)
            {
                editor.reset();
                tokeniser = tbMakeTokeniser (language);
                shownLanguage = language;
                editor = std::make_unique<juce::CodeEditorComponent> (document, tokeniser.get());
                editor->setReadOnly (true);
                editor->setLineNumbersShown (false);
                editor->setFont (juce::Font (juce::FontOptions()
                                                 .withName (juce::Font::getDefaultMonospacedFontName())
                                                 .withPointHeight (tbCodeFontPixels)));
                editor->setColour (juce::CodeEditorComponent::backgroundColourId, juce::Colour (tbEditorBackgroundArgb));
                editor->setColour (juce::CodeEditorComponent::defaultTextColourId, juce::Colour (tbEditorTextArgb));
                editor->setColour (juce::CodeEditorComponent::highlightColourId, juce::Colour (0xff264f78));

                if (tokeniser != nullptr)
                {
                    auto scheme = tokeniser->getDefaultColourScheme();

                    for (auto& type : scheme.types)
                        type.colour = tbTokenColour (type.name);

                    editor->setColourScheme (scheme);
                }

                addAndMakeVisible (*editor);
                copyButton.toFront (false);
                resized();
            }

            void showCopyIcon (bool copied)
            {
                auto icon = IconSet::find (copied ? "check-check" : "copy");

                if (icon == nullptr)
                    return;

                IconSet::tint (*icon, copied ? juce::Colour (0xff86efac) : juce::Colour (tbEditorTextArgb));
                copyButton.setImages (icon.get());
            }

            void copy()
            {
                juce::SystemClipboard::copyTextToClipboard (code);
                showCopyIcon (true);
                startTimer (tbCopiedMs);
            }

            void timerCallback() override
            {
                stopTimer();
                showCopyIcon (false);
            }

            juce::CodeDocument document;
            std::unique_ptr<juce::CodeTokeniser> tokeniser;
            std::unique_ptr<juce::CodeEditorComponent> editor;
            juce::DrawableButton copyButton;
            TbLanguage shownLanguage = TbLanguage::plain;
            juce::String code;
        };
    }

    void registerTextBlockComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Text", {}, [] { return std::make_unique<TbValueText> (false); }));
        registry.add (standardComponent ("BoldText", {}, [] { return std::make_unique<TbValueText> (true); }));
        registry.add (standardComponent ("CodeBlock", {}, [] { return std::make_unique<TbCodeBlock>(); }));
    }
}
