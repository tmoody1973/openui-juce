#include "FieldBase.h"
#include "SwitchLookAndFeel.h"

#include <algorithm>
#include <memory>

// CheckBoxGroup, RadioGroup, SwitchGroup and their item components (design 6.7, 6.10).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package), src/genui-lib.
//
//   control        value held under `name`              source
//   CheckBoxGroup  Record<string, boolean>, a key for    CheckBoxGroup/schema.ts:19 (`reactive(z.record(string, boolean))`);
//                  EVERY item (item `name`)              index.tsx:46-53 getAggregate fills every item:
//                                                         stored?.[name] ?? defaultChecked ?? false; 76-78 a tick writes
//                                                         { ...getAggregate(), [name]: val }
//   SwitchGroup    the same                              SwitchGroup/schema.ts:18; index.tsx:41-48, 63-66
//   RadioGroup     the chosen item `value` (string)      RadioGroup/index.tsx:34 `reactive(z.string())`; :48 shown value is
//                                                         `field.value ?? defaultValue`; :63-69 a pick writes the string
//   `value` is $binding-able on all three (the three schemas above); a bound control writes its `$var`.
//
//   validation     CheckBoxGroup and RadioGroup: rules from `rules`; a registration only when `!isStreaming && hasRules`
//                  (CheckBoxGroup:55-61, RadioGroup:50-56), and a check at EVERY change, at once (CheckBoxGroup:79-81,
//                  RadioGroup:66-68). There is no blur check (no focus handler). SwitchGroup has no `rules` and no check.
//   nothing chosen CheckBoxGroup sends the aggregate with every key false (CheckBoxGroup:77); RadioGroup has no way to
//                  clear a choice (Radix: a click on the chosen item does nothing).
//
// CHECKBOXGROUP "REQUIRED" (carry from Milestone 2): the reference's lang-core fails `required` on an all-false
//   object with "At least one option is required" (lang-core dist/validation-Bv8wBmzC.mjs:4190). Spec 5.4 fails
//   `required` only on an EMPTY value (null, "", [], {}), and {a: false} is not empty (spec/language.md:393).
//   DECISION: the spec stays as written (lang/ is unchanged and says {a: false} passes), and this component sends
//   the validator an EMPTY value when nothing is ticked (validationValue returns void), exactly as the reference's
//   own Chips and OptionCards do (Chips/index.tsx:81-86). So a required group with nothing ticked fails, as the
//   reference's does, and the message is the spec's "This field is required". The store still holds the
//   all-false object, as the reference's does. The test "CheckBoxGroup required" shows both halves.
//
// DEFAULTS (m3-rulings.md Ruling 16): the per-item fallback `stored?.[name] ?? defaultChecked ?? false` stays as the reference's getAggregate
//   has it (CheckBoxGroup/index.tsx:46-53, SwitchGroup:41-48), and a radio's default shows only when nothing is stored.
//   A CheckBoxItem/SwitchItem `defaultChecked` and a RadioGroup `defaultValue` are SHOWN while the
//   store has no entry, and never written (the reference does the same for these three). Validation checks what is shown.
//
// DEVIATIONS (m3-rulings.md Ruling 14): the reference disables every control while a reply streams (`disabled={isStreaming}`,
//   CheckBoxGroup:83, RadioGroup:70, SwitchGroup:67). Here they stay usable: a person may fill a form while it
//   streams in.
//
// componentType in formState: the reference passes none for these three (useStateField passes `void 0`,
//   react-lang dist/index.mjs:1310). Our call: "checkboxgroup", "radiogroup", "switchgroup".
//
// SIZES come from the CSS cited in SwitchLookAndFeel.h; the group is `.openui-checkbox-group` etc. (checkBoxGroup.css:41,
//   radioGroup.css:58, switchGroup.css:82):
//
//   what                 CSS                                                        px
//   group border         1px solid (transparent in the clear variant)                1 each side
//   gap between items    space-xs                                                    6
//   card, sunk padding   space-m (SwitchGroup variant only; CheckBoxGroup and       12
//                        RadioGroup pass no variant, so they are `clear`)
//   row height           2 + max(box 4 + 16, text) + 2, text = lines x 24            24 for a box and no text
//
// NOTIFICATION PATH (JUCE 9.0.7, .cache/deps/juce-src, widgets and buttons):
//   ToggleButton. A mouse click: Button::mouseUp -> internalClickCallback (juce_Button.cpp:484-502, 364-378) sets the
//   state and calls onClick in the same call: SYNCHRONOUS, so there is no moment where the control shows a pick the
//   store does not know. triggerClick() (a key press, a test) only POSTS the click (juce_Button.cpp:359-362); nothing
//   changes until the posted click runs, state and callback together. No in-flight guard is needed. A radio group's
//   other buttons are turned off with their click callbacks first (setToggleState, juce_Button.cpp:178-208): the
//   handler ignores a button that is off.

namespace openui::render
{
    namespace
    {
        constexpr int choiceBorder = 1, choiceItemGap = 6, choiceGroupPad = 12;
        constexpr int choiceRadioId = 1;

        struct ChoiceItem
        {
            juce::String key, label, description;
            bool hasDefault = false, defaultChecked = false;

            bool operator== (const ChoiceItem& o) const
            {
                return key == o.key && label == o.label && description == o.description
                    && hasDefault == o.hasDefault && defaultChecked == o.defaultChecked;
            }
        };

        enum class ChoiceKind { checkbox, radio, switchItems };

        juce::String choiceKindName (ChoiceKind k)
        {
            return k == ChoiceKind::checkbox ? "checkbox" : k == ChoiceKind::radio ? "radio" : "switch";
        }

        juce::String choiceTypeName (ChoiceKind k)
        {
            return k == ChoiceKind::checkbox ? "checkboxgroup" : k == ChoiceKind::radio ? "radiogroup" : "switchgroup";
        }

        //======================================================================
        /** CheckBoxGroup, SwitchGroup (a record of booleans) and RadioGroup (one string). */
        class ChoiceRowsComponent final : public FieldBase
        {
        public:
            explicit ChoiceRowsComponent (ChoiceKind k) : FieldBase (choiceTypeName (k)), kind (k) {}

            ~ChoiceRowsComponent() override
            {
                for (auto& b : buttons)
                    b->setLookAndFeel (nullptr);   // members go in reverse order, so `buttons` is released before `look`: this is belt and braces,
                                                    // so no button ever holds the look while the vector is torn down
            }

            int getPreferredHeight (int width) override
            {
                const auto rowWidth = std::max (1, width - 2 * inset());
                int total = 2 * inset();

                for (size_t i = 0; i < items.size(); ++i)
                    total += rowHeight (items[i], rowWidth) + (i > 0 ? choiceItemGap : 0);

                return total;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

            void resized() override
            {
                const auto rowWidth = std::max (1, getWidth() - 2 * inset());
                int y = inset();

                for (size_t i = 0; i < buttons.size(); ++i)
                {
                    const auto h = rowHeight (items[i], rowWidth);
                    setLines (*buttons[i], items[i], rowWidth);
                    buttons[i]->setBounds (inset(), y, rowWidth, h);
                    y += h + choiceItemGap;
                }
            }

            void paint (juce::Graphics& g) override
            {
                if (variant == "clear")
                    return;

                const auto r = getLocalBounds().toFloat().reduced (0.5f);

                if (variant == "sunk")
                {
                    g.setColour (findColour (juce::TextEditor::backgroundColourId));
                    g.fillRoundedRectangle (r, theme::themeOf (*this).radiusLarge);
                }

                g.setColour (findColour (juce::GroupComponent::outlineColourId));
                g.drawRoundedRectangle (r, theme::themeOf (*this).radiusLarge, 1.0f);   // the group frame has a card's corner (not the reference's radius-xl)
            }

        protected:
            void applyProps (const juce::var& props) override
            {
                const auto newVariant = kind == ChoiceKind::switchItems && props["variant"].isString()
                                            && props["variant"].toString().isNotEmpty()
                                            ? props["variant"].toString() : juce::String ("clear");   // SwitchGroup:55
                const auto newDefault = kind == ChoiceKind::radio ? fieldText (props["defaultValue"]) : juce::String();
                std::vector<ChoiceItem> next;

                if (auto* list = props["items"].getArray())
                    for (const auto& item : *list)
                    {
                        if (lang::asComponent (item) == nullptr)
                            continue;

                        ChoiceItem c;
                        c.key = fieldText (item[kind == ChoiceKind::radio ? "value" : "name"]);
                        c.label = fieldText (item["label"]);
                        c.description = fieldText (item["description"]);
                        c.hasDefault = item["defaultChecked"].isBool();
                        c.defaultChecked = c.hasDefault && (bool) item["defaultChecked"];

                        if (c.key.isNotEmpty())   // a nameless item has nothing to be stored under
                            next.push_back (std::move (c));
                    }

                const auto changed = next != items || newVariant != variant;
                variant = newVariant;
                defaultRadio = newDefault;

                if (! changed)
                    return;

                items = std::move (next);
                syncButtons();
                invalidatePreferredSize();
                resized();
                repaint();
            }

            void applyIncoming (const juce::var& incoming) override
            {
                if (kind == ChoiceKind::radio)
                {
                    const auto chosen = hasStoredValue (incoming) ? fieldText (incoming) : defaultRadio;   // `field.value ?? defaultValue`, RadioGroup:48
                    synced = chosen;

                    for (size_t i = 0; i < buttons.size(); ++i)
                        if (buttons[i]->getToggleState() != (chosen.isNotEmpty() && items[i].key == chosen))
                            buttons[i]->setToggleState (chosen.isNotEmpty() && items[i].key == chosen, juce::dontSendNotification);

                    return;
                }

                for (size_t i = 0; i < buttons.size(); ++i)
                {
                    const auto stored = incoming[juce::Identifier (items[i].key)];
                    const auto wanted = stored.isBool() ? (bool) stored : items[i].defaultChecked;   // getAggregate

                    if (buttons[i]->getToggleState() != wanted)
                        buttons[i]->setToggleState (wanted, juce::dontSendNotification);
                }
            }

            juce::var shownValue() const override
            {
                if (kind == ChoiceKind::radio)
                {
                    for (size_t i = 0; i < buttons.size(); ++i)
                        if (buttons[i]->getToggleState())
                            return items[i].key;

                    return {};
                }

                juce::DynamicObject::Ptr object = new juce::DynamicObject();

                for (size_t i = 0; i < buttons.size(); ++i)
                    object->setProperty (juce::Identifier (items[i].key), buttons[i]->getToggleState());

                return juce::var (object.get());
            }

            /** Nothing ticked: an empty value, so `required` fails (the header's CHECKBOXGROUP "REQUIRED"). */
            juce::var validationValue() const override
            {
                const auto shown = shownValue();

                if (kind == ChoiceKind::radio)
                    return shown;

                for (auto& b : buttons)
                    if (b->getToggleState())
                        return shown;

                return {};
            }

        private:
            int inset() const  { return choiceBorder + (variant == "clear" ? 0 : choiceGroupPad); }

            int textWidthFor (int rowWidth) const
            {
                return rowWidth - (kind == ChoiceKind::switchItems ? choiceSwitchWidth : choiceBoxSize) - choiceTextGap;
            }

            int rowHeight (const ChoiceItem& item, int rowWidth) const
            {
                const auto font = choiceFont (16.0f);
                const auto text = (choiceLineCount (item.label, font, textWidthFor (rowWidth))
                                   + choiceLineCount (item.description, font, textWidthFor (rowWidth))) * choiceLineHeight;
                return 2 * choiceRowPad + std::max (choiceBoxTop + choiceBoxSize - choiceRowPad, text);   // box: 4 + 16
            }

            void setLines (juce::ToggleButton& button, const ChoiceItem& item, int rowWidth)
            {
                const auto font = choiceFont (16.0f);
                button.getProperties().set (SwitchLookAndFeel::labelLinesProperty(), choiceLineCount (item.label, font, textWidthFor (rowWidth)));
                button.getProperties().set (SwitchLookAndFeel::descLinesProperty(), choiceLineCount (item.description, font, textWidthFor (rowWidth)));
                button.setButtonText (item.label);
                button.setTitle (item.label);   // a screen reader announces the focused item (design 6.14)
                button.getProperties().set (SwitchLookAndFeel::descriptionProperty(), item.description);
                button.repaint();
            }

            /** One ToggleButton per item, reused in place so focus survives a streaming list. */
            void syncButtons()
            {
                while (buttons.size() > items.size())
                {
                    buttons.back()->setLookAndFeel (nullptr);
                    removeChildComponent (buttons.back().get());
                    buttons.pop_back();
                }

                while (buttons.size() < items.size())
                {
                    auto button = std::make_unique<juce::ToggleButton>();
                    button->getProperties().set (SwitchLookAndFeel::kindProperty(), choiceKindName (kind));
                    button->setLookAndFeel (&look);

                    if (kind == ChoiceKind::radio)
                        button->setRadioGroupId (choiceRadioId, juce::dontSendNotification);

                    const auto index = buttons.size();
                    button->onClick = [this, index] { clicked (index); };
                    addAndMakeVisible (*button);
                    buttons.push_back (std::move (button));
                }
            }

            void clicked (size_t index)
            {
                if (index >= items.size() || index >= buttons.size())
                    return;

                if (kind == ChoiceKind::radio)
                {
                    if (! buttons[index]->getToggleState() || items[index].key == synced)
                        return;   // a button turned off by the pick, or a click on the chosen item

                    synced = items[index].key;
                    const auto value = juce::var (synced);
                    validateNow();   // RadioGroup:66-68
                    write (value);   // last
                    return;
                }

                const auto value = shownValue();   // { ...getAggregate(), [name]: val }
                validateNow();   // CheckBoxGroup:79-81 (a SwitchGroup has no rules, so nothing)
                write (value);   // last
            }

            /** The buttons use `look`, a LookAndFeel_V4 of their own with the dark default scheme (white text), so they do not
                follow the Panel's. Its three colours are copied from the look this row is under, whenever that changes and
                when the row gets a parent (JUCE sends no lookAndFeelChanged for that). */
            void followLook()
            {
                for (const auto id : { juce::ToggleButton::textColourId, juce::ToggleButton::tickColourId, juce::ToggleButton::tickDisabledColourId })
                    look.setColour (id, getLookAndFeel().findColour (id));

                for (auto& button : buttons)
                    button->repaint();
            }

            void lookAndFeelChanged() override      { followLook(); }
            void parentHierarchyChanged() override  { followLook(); }

            const ChoiceKind kind;
            SwitchLookAndFeel look;
            std::vector<std::unique_ptr<juce::ToggleButton>> buttons;
            std::vector<ChoiceItem> items;
            juce::String variant = "clear", defaultRadio, synced;
        };

        /** `CheckBoxItem`, `RadioItem`, `SwitchItem`: data for their group, drawn by nothing
            (their reference components render null: CheckBoxGroup/index.tsx:29, RadioGroup:24, SwitchGroup:27). */
        class ChoiceItemData final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };
    }

    void registerChoiceComponents (ComponentRegistry& registry)
    {
        const auto data = [] { return std::make_unique<ChoiceItemData>(); };
        registry.add (standardComponent ("CheckBoxGroup", {}, [] { return std::make_unique<ChoiceRowsComponent> (ChoiceKind::checkbox); }));
        registry.add (standardComponent ("CheckBoxItem", {}, data));
        registry.add (standardComponent ("RadioGroup", {}, [] { return std::make_unique<ChoiceRowsComponent> (ChoiceKind::radio); }));
        registry.add (standardComponent ("RadioItem", {}, data));
        registry.add (standardComponent ("SwitchGroup", {}, [] { return std::make_unique<ChoiceRowsComponent> (ChoiceKind::switchItems); }));
        registry.add (standardComponent ("SwitchItem", {}, data));
    }
}
