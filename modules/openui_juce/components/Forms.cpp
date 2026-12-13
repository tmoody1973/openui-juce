#include "Standard.h"
#include "ToneLabel.h"

#include <algorithm>
#include <cmath>
#include <set>

// Form and FormControl (design 6.8, 6.10).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package).
//   Form         src/genui-lib/Form/index.tsx:18-29: a validation group (useCreateFormValidation) and the form
//                name for its subtree; `<div role="form" style={{display:flex, flexDirection:column, gap:16px}}>`
//                with fields first, then buttons. A div, not a <form>: Enter submits nothing.
//   FormControl  src/genui-lib/FormControl/index.tsx:22-47: label (asterisk when the input's rules.required is
//                true), the input, then the error (AlertCircle 14 + message) if there is one, else the hint.
//   errors       react-lang dist/index.mjs:1355-1420 (useCreateFormValidation): keyed by field name in the form;
//                here each field keeps its own and the FormControl reads it (FormFieldStatus, Standard.h).
//
// SIZES (dist/styles/formControl.css, label.css; tokens dist/styles/openui-defaults.css):
//
//   what                    CSS                                            px
//   Form gap                Form/index.tsx:24 `gap: "16px"`                16
//   FormControl gap         .openui-form-control gap: space-s              8
//   label line box          .openui-label font: text-body-default 16/1.5   24 per line
//   asterisk margin         .openui-label-required-asterisk space-3xs      2
//   hint line box           .openui-hint font: text-body-sm 14/1.5         21 per line
//   hint icon, gap          AlertCircle size={14}; .openui-hint gap xs     14, 6
//
// COLOURS come from the theme (MOO-948): the look's Label text colour; the error text and icon in the theme's `danger`
// (ink for the text, accent for the icon, re-derived as the look changes); the hint in its secondary ink.

namespace openui::render
{
    namespace
    {
        constexpr int formGap = 16;
        constexpr int formControlGap = 8;
        constexpr int formLabelLineBox = 24;
        constexpr int formHintLineBox = 21;
        constexpr int formAsteriskMargin = 2;
        constexpr int formHintIcon = 14, formHintIconGap = 6;

        juce::Font formFont (float pixels)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultSansSerifFontName())
                                   .withStyle ("Regular")
                                   .withPointHeight (pixels))
                .withExtraKerningFactor (-0.01f);   // letter-spacing -0.01em
        }

        /** Lines `text` wraps to at `width`, as a Label's drawFittedText wraps it (TextComponents.cpp counts the same way). */
        int formLineCount (const juce::Font& font, const juce::String& text, int width)
        {
            if (text.isEmpty())
                return 0;

            juce::GlyphArrangement glyphs;
            glyphs.addFittedText (font, text, 0.0f, 0.0f, (float) std::max (1, width), 1.0e6f,
                                  juce::Justification::topLeft, 1000000, 1.0f);
            std::set<int> baselines;

            for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
                baselines.insert (juce::roundToInt (glyphs.getGlyph (i).getBaselineY() * 16.0f));

            return std::max (1, (int) baselines.size());
        }

        int formHeightOf (juce::Component& c, int width)
        {
            if (auto* r = dynamic_cast<RenderedComponent*> (&c))
                return std::max (0, r->getPreferredHeight (width));

            return c.getHeight();
        }

        //======================================================================
        /** `Form`: the name and validation group of its subtree; a column of its fields, then its buttons. */
        class FormComponent final : public RenderedComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext&) override
            {
                name = lang::toJsString (p.props["name"]);   // the reconciler re-runs the children with the new context
            }

            void adjustChildContext (RenderContext& ctx) override
            {
                ctx.formName = name;
                ctx.validation = &validation;
            }

            void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
            {
                if (slot != "fields" && slot != "buttons")
                    return;

                auto& list = slot == "fields" ? fields : buttons;
                list.clear();

                for (auto* c : children)
                    if (c != nullptr)
                        list.emplace_back (c);

                const auto ordered = items();

                for (int i = getNumChildComponents(); --i >= 0;)
                    if (std::find (ordered.begin(), ordered.end(), getChildComponent (i)) == ordered.end())
                        removeChildComponent (i);

                for (auto* c : ordered)
                    if (c->getParentComponent() != this)
                        addAndMakeVisible (c);

                resized();
            }

            int getPreferredHeight (int width) override
            {
                int total = 0, shown = 0;

                for (auto* c : items())
                    total += (shown++ > 0 ? formGap : 0) + formHeightOf (*c, width);

                return total;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

            void resized() override
            {
                int y = 0, shown = 0;

                for (auto* c : items())
                {
                    y += shown++ > 0 ? formGap : 0;
                    const auto h = formHeightOf (*c, getWidth());
                    c->setBounds (0, y, getWidth(), h);
                    y += h;
                }
            }

        private:
            /** Fields, then buttons (Form/index.tsx:25-26). */
            std::vector<juce::Component*> items() const
            {
                std::vector<juce::Component*> out;

                for (const auto* list : { &fields, &buttons })
                    for (auto& c : *list)
                        if (c != nullptr)
                            out.push_back (c.getComponent());

                return out;
            }

            juce::String name;
            FormValidation validation;   // fields unregister before the Form goes (Reconciler: children first)
            std::vector<juce::Component::SafePointer<juce::Component>> fields, buttons;
        };

        //======================================================================
        /** `FormControl`: label, the input, then the input's error or the hint. */
        class FormControlComponent final : public RenderedComponent, public FormFieldObserver
        {
        public:
            FormControlComponent()
            {
                for (juce::Label* l : std::initializer_list<juce::Label*> { &label, &hint })
                {
                    l->setJustificationType (juce::Justification::topLeft);
                    l->setBorderSize ({ 0, 0, 0, 0 });
                    l->setMinimumHorizontalScale (1.0f);
                    l->setInterceptsMouseClicks (false, false);
                    addChildComponent (*l);
                }

                label.setComponentID ("label");
                hint.setComponentID ("hint");
                label.setFont (labelFont);
                hint.setFont (hintFont);
                label.setVisible (true);
                errorIcon = IconSet::find ("circle-alert");

                retintErrorIcon();
            }

            /** The error icon is the theme's danger accent. The ctor runs before a parent exists and JUCE sends no
                lookAndFeelChanged for that, so it is re-tinted from both hooks (replaceColour from the last colour, so idempotent). */
            void lookAndFeelChanged() override      { retintErrorIcon(); }
            void parentHierarchyChanged() override  { retintErrorIcon(); }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                labelText = lang::toJsString (p.props["label"]);
                hintText = p.props["hint"].isString() ? p.props["hint"].toString() : juce::String();
                refresh();
            }

            void adjustChildContext (RenderContext& ctx) override
            {
                ctx.fieldLabel = labelText;   // the input inside is named by it (design 6.14)
            }

            void setSlotChildren (const juce::String&, const std::vector<juce::Component*>& children) override
            {
                juce::Component* next = nullptr;

                for (auto* c : children)
                    if (c != nullptr && next == nullptr)
                        next = c;

                if (input != nullptr && input.getComponent() != next && input->getParentComponent() == this)
                    removeChildComponent (input.getComponent());

                input = next;

                if (next != nullptr && next->getParentComponent() != this)
                    addAndMakeVisible (next);

                fieldStatusChanged();
            }

            void fieldStatusChanged() override
            {
                const auto* status = dynamic_cast<FormFieldStatus*> (input.getComponent());
                error = status != nullptr ? status->fieldError() : juce::String();
                required = status != nullptr && status->fieldRequired();
                refresh();
            }

            int getPreferredHeight (int width) override  { return layOut (width).height; }
            int getPreferredWidth (int maxWidth) override   { return std::max (0, maxWidth); }

            void resized() override
            {
                const auto l = layOut (getWidth());
                label.setBounds (l.label);
                hint.setBounds (l.hint);

                if (input != nullptr)
                    input->setBounds (l.input);
            }

            void paint (juce::Graphics& g) override
            {
                if (required)
                {
                    const auto textWidth = juce::GlyphArrangement::getStringWidth (labelFont, labelText);
                    const auto x = std::min ((float) getWidth(), std::ceil (textWidth)) + (float) formAsteriskMargin;
                    g.setColour (label.findColour (juce::Label::textColourId));
                    g.setFont (labelFont);
                    g.drawText ("*", juce::Rectangle<float> (x, 0.0f, 12.0f, (float) formLabelLineBox), juce::Justification::centredLeft, false);
                }

                if (error.isNotEmpty() && errorIcon != nullptr)
                {
                    const auto top = (float) hint.getY() + (float) (formHintLineBox - formHintIcon) * 0.5f;
                    errorIcon->drawWithin (g, { 0.0f, top, (float) formHintIcon, (float) formHintIcon },
                                           juce::RectanglePlacement::centred, 1.0f);
                }
            }

        private:
            struct Layout
            {
                juce::Rectangle<int> label, input, hint;
                int height = 0;
            };

            juce::String shownHint() const  { return error.isNotEmpty() ? error : hintText; }

            Layout layOut (int width) const
            {
                Layout out;
                const auto w = std::max (0, width);
                const auto labelHeight = formLineCount (labelFont, labelText, w) * formLabelLineBox;
                out.label = { 0, 0, w, labelHeight };
                int y = labelHeight + formControlGap;   // the <label> element is there even when empty

                if (input != nullptr)
                {
                    const auto h = formHeightOf (*input, w);
                    out.input = { 0, y, w, h };
                    y += h;
                }

                const auto text = shownHint();

                if (text.isNotEmpty())
                {
                    const auto indent = error.isNotEmpty() ? formHintIcon + formHintIconGap : 0;
                    const auto h = formLineCount (hintFont, text, w - indent) * formHintLineBox;
                    out.hint = { indent, y + formControlGap, std::max (0, w - indent), h };
                    y += formControlGap + h;
                }

                out.height = y;
                return out;
            }

            /** Shows the current label, hint and error; lays out again, and asks the parents to when the height changed. */
            void refresh()
            {
                const auto text = shownHint();
                label.setText (labelText, juce::dontSendNotification);
                hint.setText (text, juce::dontSendNotification);
                if (error.isNotEmpty())   hint.setRole (&theme::Tokens::danger);
                else                      hint.setSecondary();

                hint.setVisible (text.isNotEmpty());

                const auto height = layOut (getWidth()).height;
                resized();
                repaint();

                if (height != lastHeight)
                {
                    lastHeight = height;
                    invalidatePreferredSize();
                }
            }

            juce::Label label;
            ToneLabel hint;
            juce::Font labelFont = formFont (16.0f), hintFont = formFont (14.0f);
            std::unique_ptr<juce::Drawable> errorIcon;
            juce::Colour errorIconInk = IconSet::currentColourStandIn();

            void retintErrorIcon()
            {
                const auto ink = theme::themeOf (*this).danger.accent;

                if (errorIcon == nullptr || ink == errorIconInk)
                    return;

                errorIcon->replaceColour (errorIconInk, ink);
                errorIconInk = ink;
                repaint();
            }
            juce::Component::SafePointer<juce::Component> input;
            juce::String labelText, hintText, error;
            bool required = false;
            int lastHeight = -1;
        };
    }

    void registerFormComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Form", { "fields", "buttons" },   // visit order = focus order = layout order (m3-rulings.md Ruling 20)
                                       [] { return std::make_unique<FormComponent>(); }));
        registry.add (standardComponent ("FormControl", { "input" }, [] { return std::make_unique<FormControlComponent>(); }));
    }
}
