#include "FieldBase.h"

#include <algorithm>
#include <utility>

// Input, TextArea, Select and SelectItem (design 6.7, 6.10).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package).
//   Input     src/genui-lib/Input/index.tsx:24 useStateField; 28-34 registers with the form's validation only
//             when `!isStreaming && hasRules && formValidation`, and unregisters in the effect's cleanup;
//             43 focus clears the field's error; 44-50 a change writes the value and clears the error when
//             it has rules; 51-55 blur validates the field when it has rules. No key handler: Enter does
//             nothing (the Form is a div, Form/index.tsx:24). type defaults to "text".
//   TextArea  src/genui-lib/TextArea/index.tsx: the same, `rows={rows || 3}` (line 40); textArea.css
//             `resize: none`, so the box keeps its rows and scrolls; it never grows with its text.
//   Select    src/genui-lib/Select/index.tsx: SelectItem renders nothing (22-27); items with a falsy value
//             are dropped (41-43); a pick writes the value and validates at once when it has rules (47-55);
//             the label falls back to the value (79); placeholder defaults to "Select..." (74).
//   writes    react-lang dist/index.mjs:1308-1312 (useStateField) and lang-core resolveStateField: a bound
//             field reads and writes its `$variable`; otherwise the form field. Nothing is written when a
//             field mounts, so a field is in formState only after its first write (Store::formState).
//   rules     parseStructuredRules (lang-core validation chunk): a non-array object; false, null and
//             undefined values are no rule. FormControl's asterisk: rules.required === true.
//
// DEVIATION: the reference disables these controls while a reply streams (`disabled={isStreaming}`,
// Input:56, TextArea:55, Select:70). Here they stay usable, because a person may type into a field while
// the rest of the panel streams in (plan Review Focus 1 and 2); a blur while streaming validates nothing.
//
// componentType in formState: "input" for Input (spec/fixtures/1.0/README.md:79). The reference passes no
// componentType for TextArea and Select (useStateField); here "textarea" and "select".
//
// SIZES (dist/styles/input.css, textArea.css, select.css; tokens dist/styles/openui-defaults.css):
//
//   what              CSS                                                   px
//   Input             medium: padding (xs-1=5) (m-1=11), border 1, 16/1.5      36 high (24 + 10 + 2)
//   TextArea          padding s=8 / m=12, border 1, line 16/1.5               rows x 24 + 18 (rows 3: 90)
//   Select small      trigger-sm: body-sm 14/1.5, padding (xs-1.5) s           32 (21 + 9 + 2)
//   Select medium     trigger-md: 16/1.5, padding (xs-1) (m-1)                 36
//   Select large      trigger-lg: 16/1.5, padding (s-1) m                      40 (24 + 14 + 2)
//
// COLOURS are Milestone 5: the default LookAndFeel's TextEditor and ComboBox colours.
//
// JUCE API checked against the source in .cache/deps/juce-src (9.0.7): TextEditor::textChanged and
// focusLost post their callbacks (onTextChange, onFocusLost run later); focusGained is synchronous;
// setText (text, false) sends no change and keeps the caret; ComboBox::setSelectedId (0) shows nothing.

namespace openui::render
{
    namespace
    {
        constexpr int fieldInputHeight = 36;
        constexpr int fieldLineBox = 24;
        constexpr int fieldAreaChrome = 2 * 8 + 2;
        constexpr int fieldDefaultRows = 3;
        constexpr int fieldMaxRows = 1000;   // our cap: the reference passes `rows` straight to <textarea> (TextArea/index.tsx:40; the schema is schema.ts:8), which has none

        /** `(int) rows` is undefined for NaN and for values beyond int range. Not finite or below 1 gives 0 (the
            caller then uses the default, `rows || 3`); the rest is truncated and capped at fieldMaxRows. */
        int fieldRowsFrom (const juce::var& v)
        {
            if (! (v.isDouble() || v.isInt() || v.isInt64()))
                return 0;

            const auto d = (double) v;
            return std::isfinite (d) && d >= 1.0 ? (int) juce::jmin (d, (double) fieldMaxRows) : 0;
        }
        constexpr int fieldSelectSmall = 32, fieldSelectMedium = 36, fieldSelectLarge = 40;
        constexpr juce::juce_wchar fieldPasswordChar = 0x2022;   // a bullet, as a browser masks

        juce::Font fieldFont (float pixels)
        {
            return juce::Font (juce::FontOptions()
                                   .withName (juce::Font::getDefaultSansSerifFontName())
                                   .withStyle ("Regular")
                                   .withPointHeight (pixels))
                .withExtraKerningFactor (-0.01f);
        }

        //======================================================================
        /** A TextEditor that tells a real focus change from the focus loss and regain of a move
            between parents (the reconciler gives focus back at once, before the posted blur runs). */
        struct FieldEditor final : juce::TextEditor, public InkProbe
        {
            /** The placeholder is the look's text colour at half alpha. `applyProps` runs before the editor has a parent and
                JUCE sends no lookAndFeelChanged for that, so it is re-derived from both hooks (the string is the same, the
                colour is not stored by TextEditor, so `setTextToShowWhenEmpty` is called again). */
            void setPlaceholder (const juce::String& text)
            {
                placeholder = text;
                applyPlaceholder();
            }

            void lookAndFeelChanged() override      { juce::TextEditor::lookAndFeelChanged(); applyPlaceholder(); }
            void parentHierarchyChanged() override  { juce::TextEditor::parentHierarchyChanged(); applyPlaceholder(); }

            std::optional<juce::Colour> paintedInk() const override
            {
                if (placeholder.isEmpty() || getTotalNumChars() > 0)
                    return std::nullopt;

                return placeholderInk;   // what was handed to TextEditor, so a stale colour is seen as stale
            }

            bool isSecondary() const override  { return true; }   // the reference fades a placeholder on purpose

            const juce::String& placeholderText() const  { return placeholder; }

            void focusGained (FocusChangeType cause) override
            {
                juce::TextEditor::focusGained (cause);

                if (std::exchange (blurPending, false))
                    return;   // focus came back before the blur ran: a move, not a person

                if (onRealFocus)
                    onRealFocus();
            }

            void focusLost (FocusChangeType cause) override
            {
                blurPending = true;
                juce::TextEditor::focusLost (cause);   // posts onFocusLost
            }

            std::function<void()> onRealFocus;
            bool blurPending = false;

        private:
            void applyPlaceholder()
            {
                placeholderInk = theme::hintInkOf (*this);
                setTextToShowWhenEmpty (placeholder, placeholderInk);
            }

            juce::String placeholder;
            juce::Colour placeholderInk;
        };

        /** `Input` (multiLine false) and `TextArea` (true). */
        class TextFieldComponent final : public FieldBase
        {
        public:
            explicit TextFieldComponent (bool isArea) : FieldBase (isArea ? "textarea" : "input"), area (isArea)
            {
                editor.setMultiLine (area, true);
                editor.setReturnKeyStartsNewLine (area);
                editor.setScrollbarsShown (area);
                editor.setFont (fieldFont (16.0f));
                editor.setBorder ({ 1, 1, 1, 1 });
                editor.setIndents (area ? 12 : 11, area ? 8 : 0);
                editor.setJustification (area ? juce::Justification::topLeft : juce::Justification::centredLeft);
                editor.onTextChange = [this] { textEdited(); };
                editor.onFocusLost = [this] { blurred(); };
                editor.onReturnKey = [this] { endEdit(); };   // Input only: a TextArea's Return is a new line
                editor.onRealFocus = [this] { clearError(); };   // Input:43
                // The editor consumes Escape (juce_TextEditor.cpp:1914-1919), so it never reaches the Panel: an open
                // Modal around this field is closed from here (design 6.3, reference section 16.2). Return stays consumed.
                editor.onEscapeKey = [this]
                {
                    if (overlay != nullptr && overlay->isParentOf (&editor))
                        overlay->dismiss();
                };
                addAndMakeVisible (editor);
            }

            void update (const ComponentProps& p, const RenderContext& ctx) override
            {
                overlay = ctx.services != nullptr ? ctx.services->overlay : nullptr;
                FieldBase::update (p, ctx);
            }

            int getPreferredHeight (int) override
            {
                return area ? rows * fieldLineBox + fieldAreaChrome : fieldInputHeight;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }
            void resized() override                        { editor.setBounds (getLocalBounds()); }

        protected:
            void applyProps (const juce::var& props) override
            {
                const auto placeholder = fieldText (props["placeholder"]);

                if (placeholder != editor.placeholderText())
                    editor.setPlaceholder (placeholder);

                if (area)
                {
                    const auto r = fieldRowsFrom (props["rows"]);
                    const auto newRows = r > 0 ? r : fieldDefaultRows;   // `rows || 3`

                    if (newRows != rows)
                    {
                        rows = newRows;
                        invalidatePreferredSize();
                    }

                    return;
                }

                const auto type = props["type"].isString() ? props["type"].toString() : juce::String ("text");
                const juce::juce_wchar mask = type == "password" ? fieldPasswordChar : 0;

                if (editor.getPasswordCharacter() != mask)
                    editor.setPasswordCharacter (mask);

                if (type != shownType)
                {
                    shownType = type;
                    editor.setInputRestrictions (0, type == "number" ? "0123456789.-+eE" : "");
                }
            }

            void applyIncoming (const juce::var& incoming) override
            {
                const auto raw = fieldText (incoming);
                const auto value = area ? raw : raw.removeCharacters ("\r\n");   // one line: setText asserts on newlines

                if (editor.getText() != synced)
                    return;   // a person's edit is still on its way to the store: never undo it (design 6.7)

                // Ruling R16: while the person is typing here, what the store says back (a bound parameter's clamp or
                // snap of each keystroke, the host's automation) waits for blur or Enter, so "1" in a 20-20000 cutoff
                // stays "1" and "1200" can be typed. A new source (rebound, renamed) is a different value: it shows.
                // ponytail: "typing" is a flag set by the person's edit, not keyboard focus, so it works without a
                // window; a field never blurred keeps the hold.
                if (editing && editingSource == valueSource())
                    return;

                editing = false;
                synced = value;

                if (editor.getText() == value)
                    return;

                editor.setText (value, false);

                if (! editor.hasKeyboardFocus (true))
                    editor.moveCaretToEnd();
            }

            juce::var shownValue() const override  { return editor.getText(); }

        private:
            void textEdited()
            {
                const auto text = editor.getText();

                if (text == synced)
                    return;

                synced = text;
                editing = true;
                editingSource = valueSource();

                if (hasRules())
                    clearError();   // Input:44-50

                write (text);   // last: the write may lead the host to rebuild the panel
            }

            void blurred()
            {
                if (! std::exchange (editor.blurPending, false) || editor.hasKeyboardFocus (true))
                    return;   // focus came back (a move between parents): no blur

                endEdit();
                validateNow();   // Input:51-55
            }

            /** The person left the field or pressed Enter: it shows the store's value again. */
            void endEdit()
            {
                if (std::exchange (editing, false))
                    showStoredValue();
            }

            const bool area;
            FieldEditor editor;
            juce::Component::SafePointer<OverlayHost> overlay;
            juce::String synced, shownType = "text", editingSource;
            bool editing = false;   // the person has typed since the last blur or Enter (R16)
            int rows = fieldDefaultRows;
        };

        //======================================================================
        /** `Select`: a ComboBox filled from the SelectItem values in `items`. */
        class SelectComponent final : public FieldBase
        {
        public:
            SelectComponent() : FieldBase ("select")
            {
                combo.onChange = [this] { picked(); };
                addAndMakeVisible (combo);
            }

            ~SelectComponent() override  { combo.onChange = nullptr; }

            int getPreferredHeight (int) override
            {
                return size == "small" ? fieldSelectSmall : size == "large" ? fieldSelectLarge : fieldSelectMedium;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }
            void resized() override                        { combo.setBounds (getLocalBounds()); }

        protected:
            bool acceptsBinding() const override  { return true; }

            /** The host's value changed (message thread): show it, write nothing back. */
            void hostChanged (const juce::var& v) override
            {
                if (! bindsChoice())
                    return;

                pickInFlight = false;
                synced = fieldText (v);
                showSelection();
            }

            void applyProps (const juce::var& props) override
            {
                const auto placeholder = props["placeholder"].isString() && props["placeholder"].toString().isNotEmpty()
                                             ? props["placeholder"].toString() : juce::String ("Select...");

                if (placeholder != combo.getTextWhenNothingSelected())
                    combo.setTextWhenNothingSelected (placeholder);

                const auto newSize = props["size"].isString() ? props["size"].toString() : juce::String ("medium");

                if (newSize != size)
                {
                    size = newSize;
                    invalidatePreferredSize();
                }

                std::vector<std::pair<juce::String, juce::String>> next;

                if (bindsChoice())   // the parameter's own choices; whatever options the model wrote are ignored
                    for (const auto& choice : boundValue().choices)
                        next.emplace_back (choice, choice);
                else if (auto* list = props["items"].getArray())
                    for (const auto& item : *list)
                        if (lang::asComponent (item) != nullptr && fieldText (item["value"]).isNotEmpty())   // Select:41-43
                        {
                            const auto value = fieldText (item["value"]);
                            const auto label = fieldText (item["label"]);
                            next.emplace_back (value, label.isNotEmpty() ? label : value);   // Select:79
                        }

                if (next == items)
                    return;

                const auto pick = pickPending() ? valueOf (combo.getSelectedId()) : juce::String();
                items = std::move (next);
                combo.clear (juce::dontSendNotification);

                for (size_t i = 0; i < items.size(); ++i)
                    combo.addItem (items[i].second, (int) i + 1);

                if (const auto id = idOf (pick); pick.isNotEmpty() && id > 0)
                {
                    combo.setSelectedId (id, juce::dontSendNotification);   // keep the pick; its onChange writes it
                    return;
                }

                pickInFlight = false;   // no item has the pick any more
                showSelection();
            }

            /** The store keeps a value no item has (Review Focus 5): nothing is shown, nothing is written back. */
            void applyIncoming (const juce::var& incoming) override
            {
                synced = fieldText (bindsChoice() && incoming.isVoid() ? boundValue().defaultValue : incoming);

                if (! pickPending())
                    showSelection();
            }

            juce::var shownValue() const override  { return synced; }

        private:
            /** The host owns this Select's `$variable` and it is a choice (a number or toggle there is not one: unbound). */
            bool bindsChoice() const  { return isBound() && boundValue().kind == BoundValue::Kind::choice; }

            int idOf (const juce::String& value) const
            {
                for (size_t i = 0; i < items.size(); ++i)
                    if (items[i].first == value)
                        return (int) i + 1;

                return 0;
            }

            juce::String valueOf (int id) const
            {
                return id > 0 && id <= (int) items.size() ? items[(size_t) id - 1].first : juce::String();
            }

            /** A person's pick sets the ComboBox's id now and runs onChange later (sendNotificationAsync,
                juce_ComboBox.cpp:652-658). Until then a pass must not put the store's id back. */
            bool pickPending()
            {
                pickInFlight = pickInFlight || combo.getSelectedId() != shownId;
                return pickInFlight;
            }

            void showSelection()
            {
                const auto id = idOf (synced);

                if (combo.getSelectedId() != id)
                    combo.setSelectedId (id, juce::dontSendNotification);

                shownId = id;
            }

            void picked()
            {
                pickInFlight = false;
                const auto id = combo.getSelectedId();
                shownId = id;

                if (id <= 0 || id > (int) items.size())
                    return;

                const auto value = items[(size_t) id - 1].first;

                if (value == synced)
                    return;

                synced = value;
                validateNow();   // Select:47-55: a pick validates at once

                if (bindsChoice() && link() != nullptr)
                    link()->complete (value);   // the host owns the value; the store follows it
                else
                    write (value);   // last
            }

            juce::ComboBox combo;
            std::vector<std::pair<juce::String, juce::String>> items;
            juce::String synced, size = "medium";
            int shownId = 0;   // the id this code last showed
            bool pickInFlight = false;
        };

        /** `SelectItem`: data for its Select, drawn by nothing (Select/index.tsx:22-27). */
        class SelectItemComponent final : public RenderedComponent
        {
        public:
            void update (const ComponentProps&, const RenderContext&) override {}
            int getPreferredHeight (int) override  { return 0; }
            int getPreferredWidth (int) override   { return 0; }
        };
    }

    void registerTextFieldComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Input", {}, [] { return std::make_unique<TextFieldComponent> (false); }));
        registry.add (standardComponent ("TextArea", {}, [] { return std::make_unique<TextFieldComponent> (true); }));
        registry.add (standardComponent ("Select", {}, [] { return std::make_unique<SelectComponent>(); }));
        registry.add (standardComponent ("SelectItem", {}, [] { return std::make_unique<SelectItemComponent>(); }));
    }
}
