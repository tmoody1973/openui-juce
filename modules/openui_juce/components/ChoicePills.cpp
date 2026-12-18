#include "FieldBase.h"
#include "IconSet.h"
#include "SwitchLookAndFeel.h"

#include <algorithm>
#include <memory>

// Chips, ChipItem, OptionCards and OptionCard (design 6.7, 6.10).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package).
//
//   value shape      Chips, type "single"    a string, or undefined when nothing is chosen     Chips/index.tsx:80 storedValue
//                    Chips, type "multiple"  string[] (empty when nothing is chosen)           Chips/index.tsx:80
//                    OptionCards             the same, `type` defaults to "single"             OptionCards/index.tsx:41, 91
//   not bindable     neither schema has a `value` prop (Chips/schema.ts:23-29, OptionCards/schema.ts:27-33): the field is
//                    always the form field named `name`.
//   multi-select     `type`: Chips "multiple" by default (Chips/schema.ts:25), OptionCards "single" by default
//                    (OptionCards/schema.ts:29). A click on a chosen item un-chooses it in BOTH types: toggleSelection
//                    (selectionFieldUtils.ts:70-82): single -> `selection[0] === value ? [] : [value]`; multiple -> add or
//                    remove. So a single group can be left with nothing chosen.
//   shown selection  normalizeSelection (selectionFieldUtils.ts:8-43): the stored value, else the `defaultValue`;
//                    a stored "" or an empty string chosen means nothing.
//   defaults         `defaultValue` is string | string[], shown while the store has no entry for the field (an entry,
//                    even an un-chosen single, counts). m3-rulings.md Ruling 16: it is NEVER written. The reference hydrates Chips and
//                    OptionCards (useHydrateDefaultFieldValue, formDefaultValueUtils.ts:44-54); we match Input/TextArea/
//                    Select (nothing written at mount) so the controls of one form agree.
//   validation       registered only when `!isStreaming && hasRules` (Chips:52-62); the value checked is the string
//                    (single) or the list (multiple), `undefined` when nothing is chosen (Chips:56-59), and a check runs
//                    at every toggle with the same shape (Chips:90-92). There is no blur check.
//   componentType    the reference passes "Chips" and "OptionCards" itself (Chips:88, OptionCards:99, and the hydration
//                    calls at Chips:46, OptionCards:57). Used as written.
//
// DEVIATIONS: m3-rulings.md Ruling 14, a toggle while a reply streams works (the reference ignores it: Chips:77, OptionCards:88).
//   OptionCards `topContent` as an Image waits for Milestone 4: an Image draws no top tile. The title and the
//   subtitle are inline markdown (Milestone 5, Task 2.4): two InlineMarkdown children of the card.
//
// SIZES (dist/styles/chips.css, optionCards.css; tokens openui-defaults.css):
//
//   what                       CSS                                                               px
//   chips gap                  chips.css:98 space-s                                               8 (row and column)
//   chip                       chips.css:99 padding space-xs space-s, border 1, radius-m,         34 high: 20 line + 12 + 2;
//                              label-default 16/1.25; icon box gap space-xs                       radius 8; icon gap 6
//   chip icon                  chips.css:105 14 x 14                                              14
//   cards grid gap             optionCards.css:109-110 space-m                                    12
//   cards columns              :111-113 rows of 1, 2 or 3 per getRowConfiguration (3 at most);    see choiceRows
//                              :115-121 container <= 768: 2 columns and an odd last card spans
//                              both; :118-119 container <= 480: 1 column
//   card                       :122 padding space-s-m, border 1, radius-2xl                        padding 10, border 1, radius 14
//   card content               :127 column, gap space-m                                            12 between the top tile and the text
//   card top tile (icon)       :129 2rem x 2rem, radius-s                                          32 x 32, radius 6
//   card title                 :133 body-default-heavy 16/1.5                                      24 per line, bold
//   card subtitle              :134 body-sm 14/1.5, text gap space-3xs                             21 per line, 2 above
//
// COLOURS are Milestone 5: the default LookAndFeel's colours.
//
// NOTIFICATION PATH (JUCE 9.0.7): a Button whose clickTogglesState is false (setClickingTogglesState (false), the
//   default) calls onClick synchronously from mouseUp and changes nothing itself (juce_Button.cpp:364-378, 484-502). A
//   click from triggerClick() is posted first, then runs the same way. So the control shows a pick only after its own
//   handler has set it, in the same call that writes it: no in-flight window, no guard needed.

namespace openui::render
{
    namespace
    {
        constexpr int choiceChipGap = 8, choiceChipHeight = 34, choiceChipPadX = 8, choiceChipIcon = 14, choiceChipIconGap = 6;
        constexpr int choiceCardGap = 12, choiceCardPad = 10, choiceCardTile = 32, choiceCardTileGap = 12;
        constexpr int choiceCardTitleLine = 24, choiceCardSubLine = 21, choiceCardTextGap = 2;
        constexpr int choiceCardWide = 768, choiceCardNarrow = 480;

        //======================================================================
        // selectionFieldUtils.ts, in C++

        juce::StringArray choiceStrings (const juce::var& list)
        {
            juce::StringArray out;

            if (auto* array = list.getArray())
                for (const auto& v : *array)
                    if (v.isString())
                        out.add (v.toString());

            return out;
        }

        bool choiceFirstIsString (const juce::var& v)
        {
            auto* array = v.getArray();
            return array != nullptr && ! array->isEmpty() && array->getReference (0).isString();
        }

        juce::StringArray choiceOne (const juce::String& s)
        {
            return s.isNotEmpty() ? juce::StringArray (s) : juce::StringArray();
        }

        /** normalizeSelection (selectionFieldUtils.ts:8-43). */
        juce::StringArray choiceNormalise (bool single, const juce::var& stored, const juce::var& def)
        {
            if (single)
            {
                if (stored.isString())          return choiceOne (stored.toString());
                if (choiceFirstIsString (stored)) return choiceOne ((*stored.getArray())[0].toString());
                if (def.isString())             return choiceOne (def.toString());
                if (choiceFirstIsString (def))    return choiceOne ((*def.getArray())[0].toString());
                return {};
            }

            if (stored.isArray())   return choiceStrings (stored);
            if (stored.isString())  return choiceOne (stored.toString());
            if (def.isArray())      return choiceStrings (def);
            if (def.isString())     return choiceOne (def.toString());
            return {};
        }

        /** toggleSelection (selectionFieldUtils.ts:70-82). */
        juce::StringArray choiceToggled (bool single, juce::StringArray selection, const juce::String& value)
        {
            if (single)
                return ! selection.isEmpty() && selection[0] == value ? juce::StringArray() : juce::StringArray (value);   // selection[0] === value

            if (selection.contains (value))
                selection.removeString (value);
            else
                selection.add (value);

            return selection;
        }

        /** getRowConfiguration (smallCardBlockUtils.ts:8-32) with at most 3 per row. */
        std::vector<int> choiceRows (int n)
        {
            if (n <= 0)         return {};
            if (n == 1)         return { 1 };
            if (n % 3 == 0)     return std::vector<int> ((size_t) n / 3, 3);

            if (n % 3 == 2)
            {
                std::vector<int> result ((size_t) n / 3, 3);
                result.insert (result.begin() + (long) ((result.size() + 1) / 2), 2);   // splice (ceil (len / 2), 0, 2)
                return result;
            }

            std::vector<int> result ((size_t) std::max (0, (n - 4) / 3), 3);
            result.push_back (2);
            result.push_back (2);
            return result;
        }

        //======================================================================
        struct PillItem
        {
            juce::String value, title, subtitle, iconName;
            bool disabled = false;

            bool operator== (const PillItem& o) const
            {
                return value == o.value && title == o.title && subtitle == o.subtitle && iconName == o.iconName
                    && disabled == o.disabled;
            }
        };

        /** One chip or card: a Button that paints itself. */
        class ChoicePill final : public juce::Button
        {
        public:
            explicit ChoicePill (bool isCard) : juce::Button ({}), card (isCard)
            {
                if (! card)
                    return;

                // A card's title and subtitle are inline markdown (Task 2.4). Each is a child that takes the mouse only over a link,
                // so a click anywhere else still toggles the card. They read their ink from this pill, as paintButton does.
                titleView.setBase (16.0f, true, 1.5f);
                subView.setBase (14.0f, false, 1.5f);
                titleView.setInkSource ([this] { return findColour (juce::Label::textColourId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.6f); });
                subView.setInkSource ([this]
                {
                    const auto ink = findColour (juce::Label::textColourId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.6f);
                    return isEnabled() ? theme::secondaryInkOf (*this) : ink.withMultipliedAlpha (0.65f);
                });
                addAndMakeVisible (titleView);
                addChildComponent (subView);
            }

            /** Where a link click in a card's title or subtitle goes. */
            void setLinkTarget (lang::Runtime* r, const juce::String& form)
            {
                titleView.setLinkTarget (r, form);
                subView.setLinkTarget (r, form);
            }

            void setItem (const PillItem& next)
            {
                if (next.iconName != item.iconName)
                {
                    icon = next.iconName.isNotEmpty() ? IconSet::find (next.iconName) : nullptr;
                    tint = IconSet::currentColourStandIn();
                }

                item = next;
                setEnabled (! item.disabled);
                setButtonText (item.title);

                if (card)
                {
                    titleView.setMarkdown (item.title);
                    subView.setMarkdown (item.subtitle);
                    subView.setVisible (item.subtitle.isNotEmpty());
                    setTitle (titleView.plainText());   // a screen reader announces the focused item (design 6.14)
                    resized();
                }
                else
                {
                    setTitle (item.title);
                }

                repaint();
            }

            bool hasIcon() const  { return icon != nullptr; }

            int chipWidth (int maxWidth) const
            {
                const auto text = juce::GlyphArrangement::getStringWidthInt (choiceFont (16.0f), item.title);
                const auto iconPart = hasIcon() ? choiceChipIcon + choiceChipIconGap : 0;
                return std::min (std::max (2, maxWidth), 2 + 2 * choiceChipPadX + iconPart + text);
            }

            int cardHeight (int cardWidth)
            {
                const auto textWidth = std::max (1, cardWidth - 2 - 2 * choiceCardPad);
                const auto top = hasIcon() ? choiceCardTile + choiceCardTileGap : 0;
                const auto sub = item.subtitle.isNotEmpty() ? choiceCardTextGap + subView.heightFor (textWidth) : 0;
                return 2 + 2 * choiceCardPad + top + std::max (choiceCardTitleLine, titleView.heightFor (textWidth)) + sub;
            }

            void resized() override
            {
                if (! card)
                    return;

                // Where paintCard used to draw them: below the icon tile, the subtitle two px under the title.
                const auto x = 1 + choiceCardPad;
                const auto textWidth = std::max (1, getWidth() - 2 - 2 * choiceCardPad);
                int y = 1 + choiceCardPad + (hasIcon() ? choiceCardTile + choiceCardTileGap : 0);
                const auto titleHeight = std::max (choiceCardTitleLine, titleView.heightFor (textWidth));
                titleView.setBounds (x, y, textWidth, titleHeight);
                y += titleHeight + choiceCardTextGap;
                subView.setBounds (x, y, textWidth, item.subtitle.isNotEmpty() ? subView.heightFor (textWidth) : 0);
            }

            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto on = getToggleState();
                const auto r = getLocalBounds().toFloat().reduced (0.5f);
                const auto ink = findColour (juce::Label::textColourId).withMultipliedAlpha (isEnabled() ? 1.0f : 0.6f);
                const auto line = findColour (juce::ComboBox::outlineColourId);
                const auto accent = findColour (juce::TextButton::buttonOnColourId);

                if (card)
                {
                    g.setColour (on ? findColour (juce::TextEditor::backgroundColourId) : juce::Colours::transparentBlack);
                    g.fillRoundedRectangle (r, theme::themeOf (*this).radiusLarge);   // an option card has a card's corner
                    g.setColour ((on ? accent : over && isEnabled() ? line.brighter() : line));

                    if (on)   // a chosen card has a 2 px border, not only another colour: selection is a shape in every theme
                        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), theme::themeOf (*this).radiusLarge, 2.0f);
                    else
                        g.drawRoundedRectangle (r, theme::themeOf (*this).radiusLarge, 1.0f);

                    paintCard (g, ink);
                    return;
                }

                // A chip is a pill: half its height is a shape, not a corner (JUCE caps a corner at half the side).
                const auto pill = (float) getHeight() * 0.5f;
                g.setColour (on ? accent.withAlpha (0.25f) : juce::Colours::transparentBlack);
                g.fillRoundedRectangle (r, pill);
                g.setColour (on ? accent : line);

                if (on)   // a chosen chip has a 2 px border, as a chosen card does: selection is a shape in every theme
                    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), pill, 2.0f);
                else
                    g.drawRoundedRectangle (r, pill, 1.0f);
                int x = 1 + choiceChipPadX;

                if (hasIcon())
                {
                    drawIcon (g, ink, juce::Rectangle<float> ((float) x, (float) (getHeight() - choiceChipIcon) / 2.0f,
                                                              (float) choiceChipIcon, (float) choiceChipIcon));
                    x += choiceChipIcon + choiceChipIconGap;
                }

                g.setColour (ink);
                g.setFont (choiceFont (16.0f));
                g.drawText (item.title, x, 0, getWidth() - x - 1 - choiceChipPadX, getHeight(),
                            juce::Justification::centredLeft, true);
            }

        private:
            void drawIcon (juce::Graphics& g, juce::Colour ink, juce::Rectangle<float> area)
            {
                icon->replaceColour (tint, ink);
                tint = ink;
                icon->drawWithin (g, area, juce::RectanglePlacement::centred, 1.0f);
            }

            /** The title and the subtitle are the two markdown children (resized()); this draws the icon tile only. */
            void paintCard (juce::Graphics& g, juce::Colour ink)
            {
                if (! hasIcon())
                    return;

                const auto pad = (float) (1 + choiceCardPad);
                const juce::Rectangle<float> tile (pad, pad, (float) choiceCardTile, (float) choiceCardTile);
                g.setColour (findColour (juce::TextEditor::backgroundColourId));
                g.fillRoundedRectangle (tile, theme::themeOf (*this).radiusSmall);   // an icon tile has a key's corner
                drawIcon (g, ink, tile.withSizeKeepingCentre ((float) choiceChipIcon, (float) choiceChipIcon));
            }

            const bool card;
            markdown::InlineMarkdown titleView, subView;
            PillItem item;
            std::unique_ptr<juce::Drawable> icon;
            juce::Colour tint;
        };

        //======================================================================
        /** Chips (isCards false) and OptionCards (true). */
        class ChoiceSelectionComponent final : public FieldBase
        {
        public:
            explicit ChoiceSelectionComponent (bool isCards)
                : FieldBase (isCards ? "OptionCards" : "Chips"), cards (isCards), single (isCards) {}

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }
            int getPreferredHeight (int width) override    { return layoutAt (std::max (1, width), false); }
            void resized() override                        { layoutAt (std::max (1, getWidth()), true); }

        protected:
            void applyProps (const juce::var& props) override
            {
                const auto type = props["type"].toString();
                const auto newSingle = type == "single" ? true : type == "multiple" ? false : cards;   // schema defaults
                defaultValue = props["defaultValue"];
                std::vector<PillItem> next;

                if (auto* list = props["items"].getArray())
                    for (const auto& item : *list)
                    {
                        const auto* component = lang::asComponent (item);

                        if (component == nullptr || fieldText (item["value"]).isEmpty())   // Chips:34-36, OptionCards:45-47
                            continue;

                        PillItem p;
                        p.value = fieldText (item["value"]);
                        p.title = fieldText (item[cards ? "title" : "label"]);
                        p.subtitle = cards ? fieldText (item["subtitle"]) : juce::String();
                        p.disabled = item["disabled"].isBool() && (bool) item["disabled"];
                        const auto* top = lang::asComponent (item[cards ? "topContent" : "icon"]);
                        p.iconName = top != nullptr && top->type == "Icon" ? fieldText (top->getProperty ("name")) : juce::String();
                        next.push_back (std::move (p));
                    }

                const auto changed = next != items || newSingle != single;
                single = newSingle;

                if (changed)
                {
                    items = std::move (next);
                    syncPills();
                    showSelection();
                }

                // The link target follows the host on every pass, not only when the items change (a Runtime or form can change under
                // identical items); the one place it is set, so a pill that syncPills just made gets it too.
                for (auto& pill : pills)
                    pill->setLinkTarget (hostRuntime(), hostForm());

                if (! changed)
                    return;

                invalidatePreferredSize();
                resized();
            }

            void applyIncoming (const juce::var& incoming) override
            {
                selection = choiceNormalise (single, incoming, storeHasEntry() ? juce::var() : defaultValue);
                showSelection();
            }

            juce::var shownValue() const override
            {
                if (single)
                    return selection.isEmpty() ? juce::var() : juce::var (selection[0]);

                juce::Array<juce::var> list;

                for (const auto& s : selection)
                    list.add (s);

                return juce::var (list);
            }

        private:
            void syncPills()
            {
                while (pills.size() > items.size())
                {
                    removeChildComponent (pills.back().get());
                    pills.pop_back();
                }

                while (pills.size() < items.size())
                {
                    auto pill = std::make_unique<ChoicePill> (cards);
                    const auto index = pills.size();
                    pill->onClick = [this, index] { toggled (index); };
                    addAndMakeVisible (*pill);
                    pills.push_back (std::move (pill));
                }

                for (size_t i = 0; i < pills.size(); ++i)
                    pills[i]->setItem (items[i]);
            }

            void showSelection()
            {
                for (size_t i = 0; i < pills.size(); ++i)
                    pills[i]->setToggleState (selection.contains (items[i].value), juce::dontSendNotification);
            }

            void toggled (size_t index)
            {
                if (index >= items.size())
                    return;

                selection = choiceToggled (single, selection, items[index].value);
                showSelection();
                const auto value = shownValue();   // single: the string, or void; multiple: the list
                validateNow();   // Chips:90-92 / OptionCards:101-103
                write (value);   // last
            }

            /** Places the pills for `width`; returns the height. */
            int layoutAt (int width, bool place)
            {
                return cards ? layoutCards (width, place) : layoutChips (width, place);
            }

            int layoutChips (int width, bool place)
            {
                int x = 0, y = 0;

                for (auto& pill : pills)
                {
                    const auto w = pill->chipWidth (width);

                    if (x > 0 && x + w > width)
                    {
                        x = 0;
                        y += choiceChipHeight + choiceChipGap;
                    }

                    if (place)
                        pill->setBounds (x, y, w, choiceChipHeight);

                    x += w + choiceChipGap;
                }

                return pills.empty() ? 0 : y + choiceChipHeight;
            }

            int layoutCards (int width, bool place)
            {
                const auto n = (int) pills.size();
                const auto columns = width <= choiceCardNarrow ? 1 : width <= choiceCardWide ? 2 : 0;   // 0: rows of 1 to 3
                std::vector<int> rows;

                if (columns == 0)
                    rows = choiceRows (n);
                else
                    rows.assign ((size_t) ((n + columns - 1) / columns), columns);

                int index = 0, y = 0;

                for (size_t r = 0; r < rows.size(); ++r)
                {
                    const auto inRow = std::min (rows[r], n - index);
                    const auto spansAll = columns == 2 && n % 2 == 1 && index + inRow == n && inRow == 1;   // :120
                    const auto cardsWide = spansAll ? 1 : rows[r];
                    const auto cardWidth = (width - choiceCardGap * (cardsWide - 1)) / std::max (1, cardsWide);
                    int rowHeight = 0;

                    for (int c = 0; c < inRow; ++c)
                        rowHeight = std::max (rowHeight, pills[(size_t) (index + c)]->cardHeight (cardWidth));

                    for (int c = 0; c < inRow && place; ++c)
                        pills[(size_t) (index + c)]->setBounds (c * (cardWidth + choiceCardGap), y, cardWidth, rowHeight);

                    index += inRow;
                    y += rowHeight + (r + 1 < rows.size() ? choiceCardGap : 0);
                }

                return y;
            }

            const bool cards;
            bool single;
            std::vector<std::unique_ptr<ChoicePill>> pills;
            std::vector<PillItem> items;
            juce::StringArray selection;
            juce::var defaultValue;
        };

        /** `ChipItem` and `OptionCard`: data for their group (their reference components render null:
            Chips/schema.ts:20, OptionCards/schema.ts:24). */
        class PillItemData final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };
    }

    void registerChoiceCardComponents (ComponentRegistry& registry)
    {
        const auto data = [] { return std::make_unique<PillItemData>(); };
        registry.add (standardComponent ("Chips", {}, [] { return std::make_unique<ChoiceSelectionComponent> (false); }));
        registry.add (standardComponent ("ChipItem", {}, data));
        registry.add (standardComponent ("OptionCards", {}, [] { return std::make_unique<ChoiceSelectionComponent> (true); }));
        registry.add (standardComponent ("OptionCard", {}, data));
    }
}
