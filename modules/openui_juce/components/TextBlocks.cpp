#include "Standard.h"
#include "Shared.h"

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
// subtext is the theme's secondary ink (`--openui-text-neutral-secondary`: the primary colour at 60% in the reference,
// the `secondaryInk` token here, which measures 4.5:1 or better in every theme); a `metric` subtext that starts with `+`
// is the success tone's ink and one that starts with `-` the danger tone's (genui-lib/Text L9-17).
//
// CODEBLOCK: a read-only juce::CodeEditorComponent, always dark: drawn on the theme's `display` surface in the theme's
// code colours (the light and dark ones are the reference's vscDarkPlus; high contrast's are brighter, 7:1 or better).
// Selected code is shown by a 2 px outline as well as the fill, in every theme (selection never rests on colour alone). JUCE ships three tokenisers, so only those languages are highlighted: C and C++ (cpp, c++, cxx, cc,
// c, h, hpp, hxx), Lua (lua) and XML (xml, html, svg); any other language name is shown as plain text, no diagnostic
// (the reference's plain fallback). The copy button copies `codeString`; its icon becomes check-check for 1000 ms.
// Not done: the reference's hover fade of the button and the editor's 0.5rem corner radius.

namespace openui::render
{
    namespace
    {
        //======================================================================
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
                : TextBlock ({ textBodyDefault, textBodySm }, 0, 0), heavy (heavyValue)
            {
                runs[0]->useMarkdown (markdown::MdProfile::inlineOnly);   // inline markdown: bold, italic, code, links (Task 2.4)
                runs[1]->useMarkdown (markdown::MdProfile::inlineOnly);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                linkTargets (ctx);
                const auto size = tbSizeIndex (cardTextSize (ctx, textProp (p, "size")));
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

                if (metric && subtext.startsWithChar ('+'))      runs[1]->label.setRole (&theme::Tokens::success);
                else if (metric && subtext.startsWithChar ('-')) runs[1]->label.setRole (&theme::Tokens::danger);
                else                                             runs[1]->label.setSecondary();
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

        /** The theme's code colours by the token type names JUCE's three tokenisers use (vscDarkPlus in light and dark). A
            preprocessor line is a keyword and an error is plain: the theme has no colour of their own. */
        juce::Colour tbTokenColour (const theme::Tokens& t, const juce::String& type)
        {
            if (type == "Comment")                    return t.codeComment;
            if (type == "Keyword" || type == "Preprocessor Text")  return t.codeKeyword;
            if (type == "String")                     return t.codeString;
            if (type == "Integer" || type == "Float") return t.codeNumber;

            return t.codePlain;   // Operator, Identifier, Bracket, Punctuation, Error
        }

        constexpr float tbSelectionOutline = 2.0f;   // px

        /** A CodeEditorComponent that also outlines its selection. The fill alone is a colour change (1.4:1 against the
            display in high contrast); the outline is a shape change, drawn in every theme. */
        class TbEditor final : public juce::CodeEditorComponent
        {
        public:
            using juce::CodeEditorComponent::CodeEditorComponent;

            void paint (juce::Graphics& g) override
            {
                juce::CodeEditorComponent::paint (g);
                const auto first = getSelectionStart(), last = getSelectionEnd();

                if (first.getPosition() == last.getPosition())
                    return;

                const auto top = std::max (first.getLineNumber(), getFirstLineOnScreen());
                const auto bottom = std::min (last.getLineNumber(), getFirstLineOnScreen() + getNumLinesOnScreen());
                juce::RectangleList<float> area;

                for (int line = top; line <= bottom; ++line)
                {
                    const auto from = line == first.getLineNumber() ? first.getIndexInLine() : 0;
                    const auto to = line == last.getLineNumber() ? last.getIndexInLine() : getDocument().getLine (line).trimEnd().length();
                    const auto left = getCharacterBounds ({ getDocument(), line, from });
                    const auto right = getCharacterBounds ({ getDocument(), line, std::max (from + 1, to) });
                    area.addWithoutMerging (juce::Rectangle<float> ((float) left.getX(), (float) left.getY(),
                                                                    (float) (right.getX() - left.getX()), (float) left.getHeight()));
                }

                g.setColour (findColour (juce::CodeEditorComponent::defaultTextColourId));   // still clipped to the text area by the base paint
                g.strokePath (area.toPath(), juce::PathStrokeType (tbSelectionOutline));
            }
        };

        constexpr int tbCopyButtonSize = 28, tbCopyButtonInset = 8, tbCopiedMs = 1000;   // 0.5rem
        constexpr float tbCodeFontPixels = 14.0f;                                        // --openui-text-code-default

        class TbCodeBlock final : public RenderedComponent, public InkProbe, private juce::Timer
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

            /** The editor's and the copy icon's colours are the theme's. `update` and the constructor run before a parent exists
                and JUCE sends no lookAndFeelChanged for that, so they are set from both hooks. */
            void lookAndFeelChanged() override      { applyColours(); }
            void parentHierarchyChanged() override  { applyColours(); }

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

            /** The colour the editor draws plain code in now: what `applyColours` last gave it, so a stale one is seen as stale. */
            bool textInChildren() const override  { return true; }

            std::optional<juce::Colour> paintedInk() const override
            {
                if (editor == nullptr)
                    return std::nullopt;

                return editor->findColour (juce::CodeEditorComponent::defaultTextColourId);
            }

        private:
            static constexpr int scrollbarHeight = 16;   // juce::CodeEditorComponent's default scrollbar thickness

            void rebuildEditor (TbLanguage language)
            {
                editor.reset();
                tokeniser = tbMakeTokeniser (language);
                shownLanguage = language;
                editor = std::make_unique<TbEditor> (document, tokeniser.get());
                editor->setReadOnly (true);
                editor->setLineNumbersShown (false);
                editor->setFont (juce::Font (juce::FontOptions()
                                                 .withName (juce::Font::getDefaultMonospacedFontName())
                                                 .withPointHeight (tbCodeFontPixels)));
                addAndMakeVisible (*editor);
                copyButton.toFront (false);
                appliedTokens = nullptr;
                applyColours();
                resized();
            }

            void applyColours()
            {
                const auto* t = &theme::themeOf (*this);

                if (editor == nullptr || t == appliedTokens)
                    return;

                appliedTokens = t;
                editor->setColour (juce::CodeEditorComponent::backgroundColourId, t->display);
                editor->setColour (juce::CodeEditorComponent::defaultTextColourId, t->codePlain);
                editor->setColour (juce::CodeEditorComponent::highlightColourId, t->codeHighlight);

                if (tokeniser != nullptr)
                {
                    auto scheme = tokeniser->getDefaultColourScheme();

                    for (auto& type : scheme.types)
                        type.colour = tbTokenColour (*t, type.name);

                    editor->setColourScheme (scheme);
                }

                showCopyIcon (copiedShown);
            }

            void showCopyIcon (bool copied)
            {
                copiedShown = copied;
                auto icon = IconSet::find (copied ? "check-check" : "copy");

                if (icon == nullptr)
                    return;

                const auto& t = theme::themeOf (*this);
                IconSet::tint (*icon, copied ? t.codeComment : t.codePlain);   // the green of a comment: 7:1 on the display in high contrast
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
            std::unique_ptr<TbEditor> editor;
            const theme::Tokens* appliedTokens = nullptr;
            bool copiedShown = false;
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
