#include "Standard.h"

#include <algorithm>
#include <cmath>

// Icon, Button, Buttons and IconButton (design 6.8, 6.10, 6.11).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package).
//   behaviour  src/genui-lib/{Button,Buttons,IconButton,Icon}/index.tsx and schema.ts
//   look       dist/styles/{button,buttons,iconButton}.css, token values in dist/openui-defaults.css
//   base       src/components/Button/Button.tsx (variant and size class names), IconButton/IconButton.tsx
//   icon size  src/components/_shared/icons/IconWrapper.tsx: `<IconComponent size={14} .../>`
//
// BUTTON SIZES (button.css `.openui-button-base-<size>`; base: 1 px border, font label-default, gap xs).
// Heights are line-height x 1.25 plus vertical padding plus the 2 px of border; all four come out whole.
//
//   size         padding y (px)        padding x          radius                 font (label-*)   height
//   extra-small  space-xs - 1.75 = 4.25  space-s = 8        radius-s = 6           sm 14 / 1.25     17.5 + 8.5 + 2  = 28
//   small        space-s  - 1.75 = 6.25  space-s-m = 10     radius-s + 1 = 7       sm 14 / 1.25     17.5 + 12.5 + 2 = 32
//   medium       space-s  - 1    = 7     space-s-m = 10     radius-m = 8           default 16 / 1.25  20 + 14 + 2     = 36
//   large        space-s-m - 1   = 9     space-m = 12       radius-l = 10 (base)   default 16 / 1.25  20 + 18 + 2     = 40
//
//   tokens (openui-defaults.css): space-xs 6, space-s 8, space-s-m 10, space-m 12; radius-s 6, radius-m 8,
//   radius-l 10; text-label-default 400 16px/1.25 "Inter", text-label-sm 400 14px/1.25 "Inter";
//   letter-spacing -0.01em on both. An absent or unknown `size` is "medium" (`props.size || "medium"`).
//
// BUTTONS (buttons.css): `display:flex; width:100%; gap: space-m = 12`; horizontal = row + wrap, vertical = column.
//   `direction` "row" or absent -> horizontal, "column" -> vertical, anything else -> horizontal (`?? "horizontal"`).
//   Both axes use the same gap. Align is the CSS default (stretch): a column's buttons are as wide as the group,
//   a row's buttons share their line's height.
//
// ICON BUTTON SIZES (iconButton.css `.openui-icon-button-<size>`): a square of side
//   extra-small 28, small 32, medium 36, large 40; icon 14, 16, 16, 16 px.
//   shape square: radius extra-small 6, small 7, medium 8, large 10 (radius-s, radius-s+1, radius-m, radius-l);
//   shape circle: radius-full. Defaults: variant secondary, size medium, shape square. No `type` prop.
//
// ICON: 14 px (IconWrapper). The reference falls back to a `category` icon for an unknown name; design 6.11
// says an unknown name renders no icon, and that is what is built: no icon, no size, no error. `category` is ignored.
//
// LABEL POSITION: dist/styles/button.css `.openui-button-base{display:flex; ... align-items:center}` has no
// justify-content, so in a stretched button (a column of Buttons) the label sits at the start: left, after
// the horizontal padding and the 1 px border (padX + 1), centred vertically. A row button is as wide as its
// content, so this is the same place. IconButton's CSS sets `justify-content:center`: its icon stays centred.
//
// VARIANTS (design: colours and theming are Milestone 5). Chosen here, from the default LookAndFeel only:
//   primary    filled with TextButton::buttonOnColourId, text textColourOnId
//   secondary  no fill, 1 px outline in GroupComponent::outlineColourId, text textColourOffId
//   tertiary   no fill, no outline, text textColourOffId
//   destructive (Button `type`): the same three in a fixed red (0xffd32f2f): primary red fill with white text,
//   secondary a 12 % red fill with a red outline and red text, tertiary red text.
//   hover / pressed: the fill is brightened / darkened (primary) or a 8 % / 16 % wash of the text colour is laid
//   over it (the others). Disabled: everything at half alpha. `ghost` is read as tertiary (the reference's variantMap).
//
// ACTIONS. A click runs `runtime->trigger (label, formName, action)` (an IconButton's label is its `name`).
// SUBMIT CHECK, Button/index.tsx lines 45-62 (cited at `buttonNeedsValidation`).
//
// DESTRUCTION. trigger() may delete the Panel and with it this button, in the same call. The click arrives
// through juce::Button::sendClickMessage, which holds a BailOutChecker (juce_Button.cpp) and touches nothing after
// `clicked()` once the button is gone; `ButtonFace::clicked` therefore calls the owner last and returns, and the
// owner copies what it needs to locals and touches no member after `trigger`.

namespace openui::render
{
    namespace
    {
        //======================================================================
        enum class ButtonVariant { primary, secondary, tertiary };

        struct ButtonSizeSpec
        {
            int height, padX, iconSide;
            float radius, fontPixels;
        };

        // The table above, in code. Index: extra-small, small, medium, large.
        constexpr ButtonSizeSpec buttonSizes[] = { { 28, 8, 14, 6.0f, 14.0f }, { 32, 10, 16, 7.0f, 14.0f },
                                                   { 36, 10, 16, 8.0f, 16.0f }, { 40, 12, 16, 10.0f, 16.0f } };
        constexpr int buttonMediumIndex = 2;
        constexpr int buttonGap = 12;      // space-m
        constexpr int iconPixels = 14;     // IconWrapper
        constexpr float buttonLetterSpacingEm = -0.01f;

        int buttonSizeIndex (const juce::String& name)
        {
            if (name == "extra-small")  return 0;
            if (name == "small")        return 1;
            if (name == "large")        return 3;

            return buttonMediumIndex;   // "medium", unset, or unknown
        }

        ButtonVariant buttonVariantFrom (const juce::var& v, ButtonVariant fallback)
        {
            const auto name = v.toString();

            if (name == "primary")                       return ButtonVariant::primary;
            if (name == "secondary")                     return ButtonVariant::secondary;
            if (name == "tertiary" || name == "ghost")   return ButtonVariant::tertiary;

            return fallback;
        }

        double buttonLuminance (juce::Colour c)
        {
            const auto lin = [] (float v) { return v <= 0.03928f ? (double) v / 12.92 : std::pow (((double) v + 0.055) / 1.055, 2.4); };
            return 0.2126 * lin (c.getFloatRed()) + 0.7152 * lin (c.getFloatGreen()) + 0.0722 * lin (c.getFloatBlue());
        }

        /** WCAG 2 contrast of `text` over an opaque `fill`. */
        double buttonContrast (juce::Colour text, juce::Colour fill)
        {
            const auto a = buttonLuminance (fill.overlaidWith (text)), b = buttonLuminance (fill);
            return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
        }

        /** The look's outline as a translucent wash of `ink`, as the reference's --openui-border-interactive is (ink at 12 %), so
            the border stays a line over any ground. An opaque outline does not: over a Table stripe (8 % ink on the window
            ground, 0xffdcdcdc) the light look's 0xffdddddd vanished (task 6p).

            EXACT FOR the ground least like the ink: white under dark ink, black under light ink. There the wash paints exactly
            the old opaque `outline` (light look: 0xffdddddd on white, alpha 0.133). Every ground between that one and the ink
            (the Panel's 0xffefefef, a sunk Card's 0xfff5f5f6, a stripe) gets a darker line than the opaque outline gave, so it is
            never fainter than before: on the Panel's ground 0xffcfcfcf, 1.36:1 where the opaque outline gave 1.18:1. A wash
            solved against any one darker ground would be fainter than the opaque outline on every lighter one. Falls back to
            the opaque outline when it does not lie between that ground and the ink. */
        juce::Colour buttonOutlineWash (juce::Colour outline, juce::Colour ink)
        {
            const auto level = [] (juce::Colour c) { return (c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue()) / 3.0f; };
            const auto paper = level (ink) < 0.5f ? 1.0f : 0.0f;
            const auto alpha = (paper - level (outline)) / (paper - level (ink));   // |paper - ink| >= 0.5: never a division by 0
            return alpha > 0.0f && alpha <= 1.0f ? ink.withAlpha (alpha) : outline;
        }

        juce::Font buttonFont (float pixels)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultSansSerifFontName())
                                   .withStyle ("Regular")
                                   .withPointHeight (pixels))
                .withExtraKerningFactor (buttonLetterSpacingEm);
        }

        //======================================================================
        /** What a face looks like; set by the component on each update. */
        struct ButtonLook
        {
            ButtonVariant variant = ButtonVariant::primary;
            bool destructive = false, circle = false;
            int sizeIndex = buttonMediumIndex;
        };

        /** The click target. `faceClicked` may delete the face's owner and the face with it. */
        struct ButtonActivation
        {
            virtual ~ButtonActivation() = default;
            virtual void faceClicked() = 0;
        };

        /** The one control behind Button and IconButton: a TextButton whose paint is done here, because the
            reference's variants, sizes and radii are not LookAndFeel_V4's. With an icon it draws the icon
            instead of the text. */
        class ButtonFace final : public juce::TextButton, public InkProbe
        {
        public:
            ButtonFace()  { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

            void setLook (const ButtonLook& l)
            {
                if (l.variant != look.variant || l.destructive != look.destructive || l.circle != look.circle
                    || l.sizeIndex != look.sizeIndex)
                {
                    look = l;
                    repaint();
                }
            }

            /** Takes the icon (or null); drawn tinted to the text colour. */
            void setIcon (std::unique_ptr<juce::Drawable> d)
            {
                icon = std::move (d);
                iconTint = IconSet::currentColourStandIn();
                repaint();
            }

            bool hasIcon() const  { return icon != nullptr; }

            ButtonActivation* target = nullptr;

            void clicked() override
            {
                if (target != nullptr)
                    target->faceClicked();   // last: it may delete this button
            }

            struct Colours { juce::Colour fill, border, text; };

            /** The variant's colours from the look in force now. A primary fill that does not carry its ink at 4.5:1 (the
                light scheme's white on 0xff42a2c8 is 2.9:1) is darkened until it does: derived from the look, not a constant. */
            Colours colours (bool over, bool down) const
            {
                const auto& tokens = theme::themeOf (*this);
                const auto red = tokens.danger.accent;       // the fill and the line of a destructive Button
                const auto redInk = tokens.danger.ink;       // its text on the ground
                const bool destructive = look.destructive;
                juce::Colour fill, border, text;

                switch (look.variant)
                {
                    case ButtonVariant::primary:
                        fill = destructive ? red : findColour (juce::TextButton::buttonOnColourId);
                        border = fill;
                        text = destructive ? tokens.onPrimary : findColour (juce::TextButton::textColourOnId);
                        break;

                    case ButtonVariant::secondary:
                        fill = destructive ? red.withAlpha (0.12f) : juce::Colours::transparentBlack;
                        text = destructive ? redInk : findColour (juce::TextButton::textColourOffId);
                        border = destructive ? red : buttonOutlineWash (findColour (juce::GroupComponent::outlineColourId), text);
                        break;

                    case ButtonVariant::tertiary:
                        fill = juce::Colours::transparentBlack;
                        border = juce::Colours::transparentBlack;
                        text = destructive ? redInk : findColour (juce::TextButton::textColourOffId);
                        break;
                }

                const bool enabled = isEnabled();

                if (look.variant == ButtonVariant::primary)
                {
                    fill = (enabled && down) ? fill.darker (0.2f) : (enabled && over) ? fill.brighter (0.1f) : fill;

                    for (int i = 0; i < 30 && buttonContrast (text, fill) < 4.5; ++i)
                        fill = fill.darker (0.1f);

                    border = fill;
                }

                return { fill, border, text };
            }

            std::optional<juce::Colour> paintedInk() const override
            {
                if (icon != nullptr || getButtonText().isEmpty())
                    return std::nullopt;

                return colours (false, false).text.withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f);
            }

            void paintButton (juce::Graphics& g, bool over, bool down) override
            {
                const bool enabled = isEnabled();
                const auto [fill, border, text] = colours (over, down);
                const auto size = buttonSizes[look.sizeIndex];
                const auto bounds = getLocalBounds().toFloat();
                const auto radius = look.circle ? bounds.getHeight() * 0.5f : size.radius;

                const auto alpha = enabled ? 1.0f : 0.5f;

                g.setColour (fill.withMultipliedAlpha (alpha));
                g.fillRoundedRectangle (bounds.reduced (0.5f), radius);

                if (enabled && look.variant != ButtonVariant::primary && (over || down))
                {
                    g.setColour (text.withAlpha (down ? 0.16f : 0.08f));
                    g.fillRoundedRectangle (bounds.reduced (0.5f), radius);
                }

                g.setColour (border.withMultipliedAlpha (alpha));
                g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);

                const auto ink = text.withMultipliedAlpha (alpha);

                if (icon != nullptr)
                {
                    icon->replaceColour (iconTint, ink);
                    iconTint = ink;
                    const auto side = (float) size.iconSide;
                    icon->drawWithin (g, juce::Rectangle<float> (side, side).withCentre (bounds.getCentre()),
                                      juce::RectanglePlacement::centred, 1.0f);
                }
                else
                {
                    g.setColour (ink);
                    g.setFont (buttonFont (size.fontPixels));
                    // button.css: `display:flex; align-items:center`, no justify-content: the label sits at the
                    // start, after padding and the 1 px border, centred vertically.
                    g.drawText (getButtonText(), getLocalBounds().reduced (size.padX + 1, 0),
                                juce::Justification::centredLeft, false);
                }

                if (hasKeyboardFocus (false))   // a ring in the theme's focus colour, the same 2 px in every theme (decision 008)
                {
                    const auto& tokens = theme::themeOf (*this);
                    g.setColour (tokens.focus);
                    g.drawRoundedRectangle (bounds.reduced (tokens.focusWidth * 0.5f), std::max (0.0f, radius - tokens.focusWidth * 0.5f), tokens.focusWidth);
                }
            }

        private:
            ButtonLook look;
            std::unique_ptr<juce::Drawable> icon;
            juce::Colour iconTint;
        };

        //======================================================================
        /** The reference's `needsValidation` (Button/index.tsx lines 45-62).

            ```
            const variant = (props.variant as string) || "primary";
            if (formValidation && variant === "primary") {                                   // 48
              if (action?.steps) {                                                           // 49
                const needsValidation = action.steps.some(                                   // 51
                  (s) => s.type === ACTION_STEPS.ToAssistant                                 // 52
                      || s.type === "custom_action"                                          // 53
                      || (s.type === ACTION_STEPS.Run && s.refType === "mutation"));         // 54
                if (needsValidation && !formValidation.validateForm()) return;               // 56
              } else {
                if (!formValidation.validateForm()) return;                                  // 59: no action
              }
            }
            triggerAction(label, formName, action);                                          // 62
            ```
            An `ActionValue` is `action.steps`: a ToAssistant step, a library action (the reference's
            "custom_action": anything but Set, Reset, Run, ToAssistant and OpenUrl) or a `Run` of a mutation
            makes it need validation. Anything else (a plain list, no action) always validates. */
        bool buttonNeedsValidation (const juce::var& action, const lang::Runtime* runtime)
        {
            const auto* a = lang::asAction (action);

            if (a == nullptr)
                return true;

            for (const auto& step : a->steps)
            {
                if (step.action == "ToAssistant")
                    return true;

                if (step.action == "Run")
                {
                    if (runtime != nullptr && ! step.targets.isEmpty() && runtime->isMutation (step.targets[0]))
                        return true;
                }
                else if (step.action != "Set" && step.action != "Reset" && step.action != "OpenUrl")
                {
                    return true;   // a library action
                }
            }

            return false;
        }

        //======================================================================
        /** What Button and IconButton share: the face, the click, the streaming switch. */
        class ButtonBaseComponent : public RenderedComponent, private ButtonActivation
        {
        public:
            ButtonBaseComponent()
            {
                face.target = this;
                addAndMakeVisible (face);
            }

            void resized() override  { face.setBounds (getLocalBounds()); }

        protected:
            /** The part of update() both share. */
            void applyContext (const RenderContext& ctx)
            {
                runtime = ctx.runtime;
                formName = ctx.formName;
                validation = ctx.validation;
                face.setEnabled (! ctx.streaming);
                face.setMouseCursor (ctx.streaming ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
            }

            /** The name sent with the event: a Button's `label`, an IconButton's `name`. */
            virtual juce::String clickLabel() const = 0;

            /** Whether this click validates the enclosing form first. */
            virtual bool validatesForm() const = 0;

            ButtonFace face;
            juce::var action;

        private:
            void faceClicked() override
            {
                if (runtime == nullptr)
                    return;

                if (validatesForm() && validation != nullptr && buttonNeedsValidation (action, runtime)
                    && ! validation->validateForm())
                    return;

                // trigger() may delete the Panel and this button: copies on the stack, no member read after it.
                auto* rt = runtime;
                const auto label = clickLabel();
                const auto form = formName;
                const auto act = action;
                rt->trigger (label, form, act);
            }

            lang::Runtime* runtime = nullptr;
            juce::String formName;
            FormValidation* validation = nullptr;
        };

        //======================================================================
        class ButtonComponent final : public ButtonBaseComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                applyContext (ctx);
                action = p.props["action"];
                const auto nextLabel = lang::toJsString (p.props["label"]);
                ButtonLook next;
                next.variant = buttonVariantFrom (p.props["variant"], ButtonVariant::primary);
                next.destructive = p.props["type"].toString() == "destructive";
                next.sizeIndex = buttonSizeIndex (p.props["size"].toString());
                // The reference compares the raw string (`(props.variant || "primary") === "primary"`, line 41-48):
                // an unknown variant renders as primary but does not validate.
                const auto rawVariant = p.props["variant"].toString();
                primary = rawVariant.isEmpty() || rawVariant == "primary";
                face.setLook (next);

                if (nextLabel != label || next.sizeIndex != sizeIndex)
                {
                    label = nextLabel;
                    sizeIndex = next.sizeIndex;
                    face.setButtonText (label);
                    face.setTitle (label);
                    face.repaint();
                    invalidatePreferredSize();
                }
            }

            int getPreferredHeight (int) override  { return buttonSizes[sizeIndex].height; }

            int getPreferredWidth (int maxWidth) override
            {
                const auto& size = buttonSizes[sizeIndex];
                const auto text = (int) std::ceil (juce::GlyphArrangement::getStringWidth (buttonFont (size.fontPixels), label));
                return std::min (std::max (0, maxWidth), text + 2 * size.padX + 2);
            }

        protected:
            juce::String clickLabel() const override  { return label; }
            bool validatesForm() const override       { return primary; }

        private:
            juce::String label;
            int sizeIndex = buttonMediumIndex;
            bool primary = true;
        };

        //======================================================================
        class IconButtonComponent final : public ButtonBaseComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                applyContext (ctx);
                action = p.props["action"];
                name = lang::toJsString (p.props["name"]);
                face.setTitle (name);
                ButtonLook next;
                next.variant = buttonVariantFrom (p.props["variant"], ButtonVariant::secondary);
                next.circle = p.props["shape"].toString() == "circle";
                next.sizeIndex = buttonSizeIndex (p.props["size"].toString());
                face.setLook (next);

                // The icon is a nested Icon's props: look it up only when its name changes.
                const auto* iconValue = lang::asComponent (p.props["icon"]);
                const auto iconName = iconValue != nullptr ? lang::toJsString (iconValue->getProperty ("name")) : juce::String();

                if (iconName != shownIcon)
                {
                    shownIcon = iconName;
                    face.setIcon (IconSet::find (iconName));
                }

                if (next.sizeIndex != sizeIndex)
                {
                    sizeIndex = next.sizeIndex;
                    invalidatePreferredSize();
                }
            }

            int getPreferredHeight (int) override  { return buttonSizes[sizeIndex].height; }
            int getPreferredWidth (int) override   { return buttonSizes[sizeIndex].height; }

        protected:
            juce::String clickLabel() const override  { return name; }
            bool validatesForm() const override       { return false; }   // the reference's IconButton never validates

        private:
            juce::String name, shownIcon;
            int sizeIndex = buttonMediumIndex;
        };

        //======================================================================
        class IconComponent final : public RenderedComponent
        {
        public:
            IconComponent()  { setInterceptsMouseClicks (false, false); }

            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto next = lang::toJsString (p.props["name"]);

                if (next == shownName)
                    return;

                shownName = next;
                icon = IconSet::find (next);
                tint = IconSet::currentColourStandIn();
                repaint();
                invalidatePreferredSize();
            }

            void paint (juce::Graphics& g) override
            {
                if (icon == nullptr)
                    return;

                const auto ink = findColour (juce::Label::textColourId);
                icon->replaceColour (tint, ink);
                tint = ink;
                icon->drawWithin (g, juce::Rectangle<float> ((float) iconPixels, (float) iconPixels), juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yTop, 1.0f);
            }

            int getPreferredHeight (int) override  { return icon != nullptr ? iconPixels : 0; }
            int getPreferredWidth (int) override   { return icon != nullptr ? iconPixels : 0; }

        private:
            juce::String shownName;
            std::unique_ptr<juce::Drawable> icon;
            juce::Colour tint;
        };

        //======================================================================
        /** `Buttons`: a row (wrapping) or a column of Buttons, 12 px apart. */
        class ButtonsComponent final : public RenderedComponent
        {
        public:
            void update (const ComponentProps& p, const RenderContext&) override
            {
                const auto nextColumn = p.props["direction"].toString() == "column";

                if (nextColumn != column)
                {
                    column = nextColumn;
                    invalidatePreferredSize();
                }
            }

            void setSlotChildren (const juce::String& slot, const std::vector<juce::Component*>& children) override
            {
                items.clear();

                for (auto* c : children)
                    if (c != nullptr)
                        items.emplace_back (c);

                RenderedComponent::setSlotChildren (slot, children);   // adds and removes, then calls resized()
            }

            int getPreferredHeight (int width) override  { return layOut (width).height; }

            int getPreferredWidth (int maxWidth) override
            {
                if (column)
                {
                    int widest = 0;

                    for (auto& item : items)
                        if (item != nullptr)
                            widest = std::max (widest, widthOf (*item, maxWidth));

                    return widest;
                }

                return std::max (0, maxWidth);   // width: 100%
            }

            void resized() override
            {
                const auto outcome = layOut (getWidth());

                for (size_t i = 0; i < outcome.bounds.size(); ++i)
                    if (auto* c = outcome.components[i])
                        c->setBounds (outcome.bounds[i]);
            }

        private:
            struct Outcome
            {
                std::vector<juce::Component*> components;
                std::vector<juce::Rectangle<int>> bounds;
                int height = 0;
            };

            static int widthOf (juce::Component& c, int maxWidth)
            {
                if (auto* r = dynamic_cast<RenderedComponent*> (&c))
                    return std::max (0, r->getPreferredWidth (maxWidth));

                return c.getWidth();
            }

            static int heightOf (juce::Component& c, int width)
            {
                if (auto* r = dynamic_cast<RenderedComponent*> (&c))
                    return std::max (0, r->getPreferredHeight (width));

                return c.getHeight();
            }

            Outcome layOut (int width) const
            {
                Outcome out;
                const auto w = std::max (0, width);
                int y = 0, x = 0, lineHeight = 0;
                size_t lineStart = 0;

                for (auto& item : items)
                {
                    if (item == nullptr)
                        continue;

                    const auto cw = column ? w : std::min (w, widthOf (*item, w));
                    const auto ch = heightOf (*item, cw);

                    if (! column && x > 0 && x + cw > w)   // wrap: close the line, its items share its height
                    {
                        for (auto i = lineStart; i < out.bounds.size(); ++i)
                            out.bounds[i].setHeight (lineHeight);

                        y += lineHeight + buttonGap;
                        x = 0;
                        lineHeight = 0;
                        lineStart = out.bounds.size();
                    }

                    out.components.push_back (item.getComponent());
                    out.bounds.emplace_back (x, y, cw, ch);
                    lineHeight = std::max (lineHeight, ch);

                    if (column)
                    {
                        y += ch + buttonGap;
                        lineHeight = 0;
                        lineStart = out.bounds.size();
                    }
                    else
                    {
                        x += cw + buttonGap;
                    }
                }

                for (auto i = lineStart; i < out.bounds.size(); ++i)
                    out.bounds[i].setHeight (lineHeight);

                out.height = column ? std::max (0, y - buttonGap) : (out.bounds.empty() ? 0 : y + lineHeight);
                return out;
            }

            std::vector<juce::Component::SafePointer<juce::Component>> items;
            bool column = false;
        };
    }

    void registerButtonComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Icon", {}, [] { return std::make_unique<IconComponent>(); }));
        registry.add (standardComponent ("Button", {}, [] { return std::make_unique<ButtonComponent>(); }));
        registry.add (standardComponent ("Buttons", { "buttons" }, [] { return std::make_unique<ButtonsComponent>(); }));
        registry.add (standardComponent ("IconButton", {}, [] { return std::make_unique<IconButtonComponent>(); }));
    }
}
