#include "FieldBase.h"
#include "SwitchLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

// Slider (design 6.7, 6.10).
//
// REFERENCE: tools/export-library/node_modules/@openuidev/react-ui 0.20.3 (the pinned package).
//   Slider/index.tsx, Slider/schema.ts, components/Slider/SliderBlock.tsx and Slider.tsx.
//
//   value shape      number[]: one number, or two (a range). schema.ts:11 `defaultValue: z.array(z.number())`,
//                    schema.ts:14 `value: reactive(z.array(z.number()))`; the shown value is `field.value ?? defaultValue`
//                    (index.tsx:27); a write is the whole array, sorted (SliderBlock.tsx:274 `[...v].sort((a, b) => a - b)`).
//                    With no value and no default the slider shows [min] (SliderBlock.tsx:74), and writes nothing.
//   one or two thumbs  `value.length > 1` is a range (SliderBlock.tsx:121, Slider.tsx:65): two thumbs.
//   continuous       the value box is a typed number (SliderBlock.tsx:203-240, ValueInput 16-58): empty text is 0, text
//                    that is not a number changes nothing (:41-47), a typed number is stored as typed even out of range
//                    or with min above max (:206-214, :229), and an error line shows under the boxes (:219-238):
//                    "Invalid number" for NaN, `Value must be between ${min} and ${max}` out of range, "Min must be
//                    less than max" for a range whose first is above its second (:78-88); the first of min then max error.
//   discrete         the value control is a drop-down of min, min + step ... max (SliderBlock.tsx:130-199): one for a
//                    single value, two for a range (the low one lists options below the high value, the high one options
//                    above the low value, :149-151, :170-172), and the track shows a dot at each step (Slider.tsx:102-124).
//                    `variant` drives nothing else (Slider.tsx:279-282). No error line for discrete (:256-257).
//   streaming        no value control while streaming, discrete or not (SliderBlock.tsx:126-129, 256-257), and no dots
//                    (:281). Both come back when the stream ends. The thumb stays usable (m3-rulings.md Ruling 14).
//   value pop-up     slider.css .openui-slider-thumb-value: a small bubble above the thumb with the value, on hover or
//                    focus. Here: JUCE's own pop-up while dragging (Slider::setPopupDisplayEnabled
//                    (shouldShowOnMouseDrag, shouldShowOnMouseHover, parentComponentToUse, hoverTimeout),
//                    juce_Slider.h:697), on the desktop so the header does not clip it.
//   step             `effectiveStep = isDiscrete ? (step ?? 1) : Math.max(1, step ?? 1)` (SliderBlock.tsx:123): a
//                    CONTINUOUS slider never steps finer than 1, a discrete one uses `step` as given.
//   when it writes   onValueCommit (index.tsx:46-51) is called 200 ms after the last change (SliderBlock.tsx:95-101,
//                    lodash debounce) and on unmount; it writes the array and, with rules, validates `vals[0]` (a number).
//                    THE 200 ms DEBOUNCE IS LEFT OUT ON PURPOSE (m3-rulings.md Ruling 17): the React component re-renders on every
//                    keystroke and drag tick, so it needs the debounce to avoid a store write each time; here a drag
//                    writes once, at its end, and the Panel already coalesces store -> control updates to one pass per frame.
//                    Registered with the form's validation only when `!isStreaming && hasRules` (index.tsx:29-35).
//                    A blur has no check. Here: a write at the end of a drag (JUCE's onDragEnd), at once for a key, wheel or
//                    typed value (no 200 ms wait; the write is the same). A pass during a drag never moves the thumb.
//   label            `props.label || name` (index.tsx:39).
//   componentType    none in the reference (useStateField, react-lang dist/index.mjs:1310); ours: "slider".
//
// DEVIATIONS:
//   - m3-rulings.md Ruling 14: the slider stays usable while a reply streams (the reference: `disabled={isStreaming}`, index.tsx:52).
//   - Defaults (m3-rulings.md Ruling 16): `defaultValue` is shown while the store has no entry and never written, as the reference does.
//   - The range is clamped to (min, min + 1] when max <= min: JUCE asserts on an empty range.
//   - The error line has no AlertCircle icon (icons are Milestone 4's IconSet; the text is the reference's).
//   - A stored value outside the range, or a pair out of order, is SHOWN as stored in the boxes (as the reference does) while
//     the thumbs are drawn clamped and sorted.
//
// SIZES (dist/styles/slider.css; tokens openui-defaults.css), top to bottom:
//
//   what                   CSS                                                      px
//   header (label, boxes)  slider.css:23 flex, centred; boxes are 36 high (:27)       36 (60 with an error line)
//   header margin          slider.css:23 space-s + space-xs                           14 (8 with an error line, :24)
//   error line             slider.css error-message: label-sm 17.5, gap space-xs     18, 6 below the boxes
//                          below the boxes (controls column), right aligned
//   track container        slider.css:5 height 10, padding 0 10; the thumb is 20      10 (thumb 20, centred on it)
//   labels margin          slider.css:20 space-s                                      8
//   min / max labels       slider.css:20 label-sm 14/1.25 = 17.5, padding 0 space-2xs  18 (17.5 rounded up), 4 each side
//   value box, single      slider.css:30-31 continuous input 80 wide, discrete 100     80 / 100
//   value box, range       slider.css:28-29 continuous 64 each, discrete 80 each;      64 / 80 each,
//                          the separator is 8 x 2 (:39), gap space-xs (:33-34)         6 + 8 + 6 between
//   thumb                  slider.css:11 20 x 20, radius-s                              20
//
// COLOURS are Milestone 5: the default LookAndFeel's slider and label colours.
//
// NOTIFICATION PATH (JUCE 9.0.7, widgets/juce_Slider.cpp):
//   one thumb, drag: setValue (..., sendNotificationSync) (:946)  -> onValueChange at once. SYNCHRONOUS.
//   two thumbs, drag: setMinValue / setMaxValue (..., sendNotificationAsync) (:951, :961) -> the thumb has moved and
//                     onValueChange runs LATER. ASYNCHRONOUS: this is the window the Select's "pick in flight" guard is for.
//                     Guard: `applyIncoming` does nothing while the slider shows other values than the ones last
//                     synced (an edit the store has not heard about, a drag, or a posted notification). Test:
//                     "Slider: a pass before the two-thumb notification keeps the thumb".
//   key, wheel, the value box: setValue (..., sendNotificationSync) (:1057, :1123, :1166, textChanged) -> synchronous,
//                     each inside a drag notification (ScopedDragNotification).
//   ComboBox (a discrete value control): a user pick notifies ASYNCHRONOUSLY, as Task 9's Select does. The drop-down shows
//                     the pick at once but the slider has not moved: `pickPending()` makes `showOptions` leave the
//                     drop-down's selection alone (mutation G3 in the report shows the test fails without it). Test:
//                     "Slider discrete: ... a pick in flight survives a pass".
//   Label (the value box): onTextChange runs when the typed text is committed (juce_Label.cpp:465-474), synchronous;
//                     the slider is not moved until then, so no edit is hidden from the store.

namespace openui::render
{
    namespace
    {
        constexpr int sliderHeader = 36, sliderHeaderGap = 14, sliderHeaderGapError = 8, sliderTrack = 10, sliderThumb = 20,
                      sliderLabelGap = 8, sliderLabelHeight = 18, sliderBoxSingle = 80, sliderBoxSingleDiscrete = 100,
                      sliderBoxRange = 64, sliderBoxRangeDiscrete = 80, sliderBoxGap = 6, sliderSeparator = 8,
                      sliderLabelInset = 4, sliderDotSize = 4, sliderErrorLine = 18, sliderErrorGap = 6;


        /** `String (v)` without a trailing ".0": 30 shows "30", 0.25 shows "0.25". */
        juce::String sliderText (double v)
        {
            return juce::String (v, 8).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
        }

        /** formatNumber (Slider.tsx:5-19): 1000 and up in Intl's compact short form, lower case. An approximation of
            Intl.NumberFormat compact: one decimal under 100 of the unit, whole numbers above. */
        juce::String sliderCompact (double v)
        {
            if (v < 1000.0)
                return sliderText (v);

            const auto unit = v >= 1.0e9 ? 1.0e9 : v >= 1.0e6 ? 1.0e6 : 1000.0;
            const auto letter = unit > 1.0e8 ? "b" : unit > 1.0e5 ? "m" : "k";
            const auto scaled = v / unit;
            return (scaled < 100.0 ? sliderText (std::round (scaled * 10.0) / 10.0) : juce::String (juce::roundToInt (scaled))) + letter;
        }

        /** The numbers of a `number[]` as stored (not sorted); false for anything else. */
        bool sliderNumbers (const juce::var& v, std::vector<double>& out)
        {
            auto* list = v.getArray();

            if (list == nullptr || list->isEmpty())
                return false;

            out.clear();

            for (const auto& n : *list)
                if (n.isDouble() || n.isInt() || n.isInt64())
                    out.push_back ((double) n);

            return ! out.empty();
        }

        /** SliderBlock.tsx:76-90: the message for the first value, and for the second. */
        std::pair<juce::String, juce::String> sliderErrors (const std::vector<double>& values, double lo, double hi)
        {
            const auto check = [&] (double v) -> juce::String
            {
                if (std::isnan (v))
                    return "Invalid number";

                if (v < lo || v > hi)
                    return "Value must be between " + sliderText (lo) + " and " + sliderText (hi);

                return {};
            };

            std::pair<juce::String, juce::String> out { check (values.empty() ? lo : values[0]),
                                                        check (values.size() > 1 ? values[1] : lo) };

            if (values.size() > 1 && values[0] > values[1])
                out.first = "Min must be less than max";

            if (values.size() < 2)
                out.second = {};

            return out;
        }

        bool sliderSame (double a, double b)  { return std::abs (a - b) <= 1.0e-9 * (1.0 + std::abs (a)); }

        //======================================================================
        class SliderComponent final : public FieldBase
        {
        public:
            SliderComponent() : FieldBase ("slider")
            {
                slider.setWantsKeyboardFocus (true);   // arrow keys move it (design 6.14); JUCE's default is off
                slider.setSliderStyle (juce::Slider::LinearHorizontal);
                slider.setRange (minValue, maxValue, interval);   // JUCE's own default is 0 to 10
                slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                slider.setPopupDisplayEnabled (true, false, nullptr);   // the value pop-up, while dragging
                slider.onDragStart = [this] { dragging = true; };
                slider.onDragEnd = [this] { dragging = false; commit(); };
                slider.onValueChange = [this] { typedOver.reset(); showControls(); if (! dragging) commit(); };
                addAndMakeVisible (slider);

                title.setFont (choiceFont (16.0f));
                title.setMinimumHorizontalScale (1.0f);
                addAndMakeVisible (title);

                boxA.setComponentID ("boxA");
                boxB.setComponentID ("boxB");

                for (auto* box : { &boxA, &boxB })
                {
                    box->setJustificationType (juce::Justification::centredRight);
                    box->setBorderSize ({ 1, 8, 1, 8 });   // padding space-s (slider.css:37)
                    box->setFont (choiceFont (16.0f));
                    addChildComponent (*box);
                }

                boxA.onTextChange = [this] { typed (0); };
                boxB.onTextChange = [this] { typed (1); };

                for (auto* combo : { &comboA, &comboB })
                    addChildComponent (*combo);

                comboA.onChange = [this] { picked (0); };
                comboB.onChange = [this] { picked (1); };

                error.setComponentID ("error");
                error.setFont (choiceFont (14.0f));
                error.setJustificationType (juce::Justification::topRight);
                retintError();
                error.setInterceptsMouseClicks (false, false);
                addChildComponent (error);

                for (auto* l : { &minLabel, &maxLabel })
                {
                    l->setFont (choiceFont (14.0f));
                    l->setMinimumHorizontalScale (1.0f);
                    l->setInterceptsMouseClicks (false, false);
                    addAndMakeVisible (*l);
                }

                maxLabel.setJustificationType (juce::Justification::topRight);
            }

            int getPreferredHeight (int) override
            {
                return headerHeight() + headerGap() + sliderTrack + sliderLabelGap + sliderLabelHeight;
            }

            int getPreferredWidth (int maxWidth) override  { return std::max (0, maxWidth); }

            void resized() override
            {
                const auto w = getWidth();
                const auto boxW = range ? (discrete ? sliderBoxRangeDiscrete : sliderBoxRange)
                                        : (discrete ? sliderBoxSingleDiscrete : sliderBoxSingle);
                const auto gap = sliderBoxGap + sliderSeparator + sliderBoxGap;
                const auto boxesW = range ? 2 * boxW + gap : boxW;
                boxB.setBounds (w - boxW, 0, boxW, sliderHeader);
                boxA.setBounds (w - boxesW, 0, boxW, sliderHeader);
                comboB.setBounds (boxB.getBounds());
                comboA.setBounds (boxA.getBounds());
                error.setBounds (std::max (0, w - 400), sliderHeader + sliderErrorGap, std::min (w, 400), sliderErrorLine);
                title.setBounds (0, showingError() ? 6 : 11, std::max (0, w - boxesW - sliderBoxGap), 20);   // flex-start with an error
                const auto trackTop = headerHeight() + headerGap();
                slider.setBounds (0, trackTop - (sliderThumb - sliderTrack) / 2, w, sliderThumb);
                const auto labelsTop = trackTop + sliderTrack + sliderLabelGap;
                minLabel.setBounds (sliderLabelInset, labelsTop, std::max (0, w / 2 - sliderLabelInset), sliderLabelHeight);
                maxLabel.setBounds (w / 2, labelsTop, std::max (0, w / 2 - sliderLabelInset), sliderLabelHeight);
            }

            void paint (juce::Graphics& g) override
            {
                if (! range || isStreaming())
                    return;

                const auto boxW = discrete ? sliderBoxRangeDiscrete : sliderBoxRange;
                const auto x = getWidth() - boxW - sliderBoxGap - sliderSeparator;
                g.setColour (findColour (juce::Label::textColourId).withAlpha (0.65f));
                g.fillRect (x, sliderHeader / 2 - 1, sliderSeparator, 2);   // 8 x 2 (slider.css:39)
            }

            void paintOverChildren (juce::Graphics& g) override
            {
                if (! discrete || isStreaming() || interval <= 0.0 || maxValue <= minValue)
                    return;

                const auto steps = (int) std::floor ((maxValue - minValue) / interval);
                const auto left = (float) slider.getX() + (float) sliderThumb / 2.0f;
                const auto span = (float) slider.getWidth() - (float) sliderThumb;

                if (steps < 1 || span / (float) steps < (float) sliderDotSize * 2.0f)
                    return;   // dots closer than their own width are a smear

                g.setColour (findColour (juce::Label::textColourId).withAlpha (0.4f));

                for (int i = 0; i <= steps; ++i)
                {
                    const auto x = left + span * (float) i / (float) steps;
                    g.fillEllipse (x - (float) sliderDotSize / 2.0f, (float) slider.getBounds().getCentreY() - (float) sliderDotSize / 2.0f,
                                   (float) sliderDotSize, (float) sliderDotSize);   // slider.css:17
                }
            }

        protected:
            void applyProps (const juce::var& props) override
            {
                const auto number = [&] (const char* key, double fallback)
                {
                    const auto& v = props[key];
                    return v.isDouble() || v.isInt() || v.isInt64() ? (double) v : fallback;
                };

                const auto newMin = number ("min", 0.0);                                          // SliderBlock.tsx:65
                const auto newMax = std::max (number ("max", 100.0), newMin + 1.0);                // :66; see the header
                const auto newDiscrete = props["variant"].toString() == "discrete";               // index.tsx:41
                const auto step = number ("step", 1.0);
                const auto newInterval = newDiscrete ? (step > 0.0 ? step : 1.0) : std::max (1.0, step);   // :123
                const auto newLabel = props["label"].isString() && props["label"].toString().isNotEmpty()
                                          ? props["label"].toString() : lang::toJsString (props["name"]);   // index.tsx:39
                defaultValue = props["defaultValue"];

                title.setText (newLabel, juce::dontSendNotification);

                if (! juce::exactlyEqual (newMin, minValue) || ! juce::exactlyEqual (newMax, maxValue)
                    || ! juce::exactlyEqual (newInterval, interval) || newDiscrete != discrete)
                {
                    const auto settled = ! primed || currentValues() == synced;
                    minValue = newMin;
                    maxValue = newMax;
                    interval = newInterval;
                    discrete = newDiscrete;
                    slider.setRange (minValue, maxValue, interval);

                    if (settled && primed)
                        synced = currentValues();   // a new range may clamp the value: that is not a person's edit

                    minLabel.setText (sliderCompact (minValue), juce::dontSendNotification);
                    maxLabel.setText (sliderCompact (maxValue), juce::dontSendNotification);

                    for (auto* box : { &boxA, &boxB })
                        box->setEditable (! discrete, false, false);

                    comboKeys[0] = comboKeys[1] = {};   // the option lists are rebuilt
                    repaint();
                }

                if (shownStreaming != isStreaming())
                {
                    shownStreaming = isStreaming();
                    repaint();
                }

                showControls();
            }

            void applyIncoming (const juce::var& incoming) override
            {
                if (primed && currentValues() != synced)
                    return;   // a drag, a typed value or an unreported move: never undo it (header: NOTIFICATION PATH)

                std::vector<double> wanted;

                // `field.value ?? defaultValue` (index.tsx:27): the default shows only when nothing is stored. A stored value
                // of another shape is not a number list, so it shows as [min] (SliderBlock.tsx:74), never as the default.
                const auto numbers = sliderNumbers (hasStoredValue (incoming) ? incoming : defaultValue, wanted);

                if (! numbers)
                    wanted = { minValue };

                if (wanted.size() > 2)
                    wanted.resize (2);

                const auto wantRange = wanted.size() > 1;

                if (wantRange != range)
                {
                    range = wantRange;
                    slider.setSliderStyle (range ? juce::Slider::TwoValueHorizontal : juce::Slider::LinearHorizontal);
                    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                    comboKeys[0] = comboKeys[1] = {};
                    invalidatePreferredSize();
                    resized();
                    repaint();
                }

                setThumbs (wanted);
                typedOver.reset();

                if (currentValuesOfSlider() != wanted)
                    typedOver = wanted;   // shown as stored (SliderBlock.tsx:74, 206), the thumb is drawn clamped and sorted

                synced = currentValues();
                primed = true;
                showControls();
            }

            juce::var shownValue() const override
            {
                juce::Array<juce::var> list;

                for (const auto v : currentValues())
                    list.add (v);

                return juce::var (list);
            }

            /** index.tsx:49: the check is on `vals[0]`, a number. */
            juce::var validationValue() const override  { return currentValues().front(); }

        private:
            std::vector<double> currentValuesOfSlider() const
            {
                if (range)
                    return { slider.getMinValue(), slider.getMaxValue() };

                return { slider.getValue() };
            }

            /** What the control holds: the typed or stored numbers (even out of range), else the thumbs'. */
            std::vector<double> currentValues() const  { return typedOver ? *typedOver : currentValuesOfSlider(); }

            /** The thumbs, clamped to the range and in order. */
            void setThumbs (std::vector<double> values)
            {
                for (auto& v : values)
                    v = juce::jlimit (minValue, maxValue, v);

                std::sort (values.begin(), values.end());

                if (range)
                    slider.setMinAndMaxValues (values[0], values[1], juce::dontSendNotification);
                else
                    slider.setValue (values[0], juce::dontSendNotification);
            }

            bool showingError() const  { return errorText().isNotEmpty(); }

            /** SliderBlock.tsx:256-257: continuous, not streaming; the first of min and max error. */
            juce::String errorText() const
            {
                if (discrete || isStreaming() || ! primed)
                    return {};

                const auto errors = sliderErrors (currentValues(), minValue, maxValue);
                return errors.first.isNotEmpty() ? errors.first : errors.second;
            }

            int headerHeight() const  { return showingError() ? sliderHeader + sliderErrorGap + sliderErrorLine : sliderHeader; }
            int headerGap() const     { return showingError() ? sliderHeaderGapError : sliderHeaderGap; }

            /** The error text and the bad boxes' outlines are the theme's danger tokens. The constructor and `update` run before a
                parent exists (JUCE sends no lookAndFeelChanged then), so both hooks derive them again. */
            void lookAndFeelChanged() override      { retintError(); }
            void parentHierarchyChanged() override  { retintError(); }

            void retintError()
            {
                const auto& danger = theme::themeOf (*this).danger;
                error.setColour (juce::Label::textColourId, danger.ink);
                boxA.setColour (juce::Label::outlineColourId, badBox[0] ? danger.accent : juce::Colours::transparentBlack);
                boxB.setColour (juce::Label::outlineColourId, badBox[1] ? danger.accent : juce::Colours::transparentBlack);
            }

            /** The value controls follow the values: the boxes or the drop-downs, the error line, the sizes. */
            void showControls()
            {
                const auto values = currentValues();
                const auto showValueControls = ! isStreaming();   // SliderBlock.tsx:129
                const auto errors = sliderErrors (values, minValue, maxValue);

                for (size_t i = 0; i < 2; ++i)
                {
                    const auto present = i < values.size();
                    auto& box = i == 0 ? boxA : boxB;
                    auto& combo = i == 0 ? comboA : comboB;
                    box.setVisible (showValueControls && ! discrete && present);
                    combo.setVisible (showValueControls && discrete && present);

                    if (! present)
                        continue;

                    if (! box.isBeingEdited())
                        box.setText (sliderText (values[i]), juce::dontSendNotification);

                    const auto bad = (i == 0 ? errors.first : errors.second).isNotEmpty() && ! discrete && ! isStreaming();
                    badBox[i] = bad;

                    if (discrete)
                        showOptions (i, values);
                }

                retintError();
                const auto text = errorText();
                error.setText (text, juce::dontSendNotification);
                const auto before = headerHeight();

                if (error.isVisible() != text.isNotEmpty() || shownHeader != before)
                {
                    error.setVisible (text.isNotEmpty());
                    shownHeader = before;
                    invalidatePreferredSize();
                    resized();
                }

                repaint();
            }

            /** SliderBlock.tsx:131-134, 149-151, 170-172: every step from min, narrowed by the other value for a range. */
            void showOptions (size_t index, const std::vector<double>& values)
            {
                auto& combo = index == 0 ? comboA : comboB;

                if (pickPending (index))
                    return;   // a pick the slider has not heard about stays on show, list and all

                const auto lo = range && index == 1 ? values[0] : -std::numeric_limits<double>::infinity();
                const auto hi = range && index == 0 ? values[1] : std::numeric_limits<double>::infinity();
                const auto key = juce::String (minValue) + "|" + juce::String (maxValue) + "|" + juce::String (interval) + "|"
                                 + juce::String (lo) + "|" + juce::String (hi);

                if (key != comboKeys[index])
                {
                    comboKeys[index] = key;
                    combo.clear (juce::dontSendNotification);
                    const auto count = (int) std::floor ((maxValue - minValue) / interval) + 1;

                    for (int i = 0; i < count; ++i)
                    {
                        const auto o = minValue + (double) i * interval;

                        if (o > lo && o < hi)
                            combo.addItem (sliderText (o), i + 1);
                    }
                }

                const auto v = values[index];
                bool found = false;

                for (int i = 0; i < combo.getNumItems() && ! found; ++i)
                    if (sliderSame (combo.getItemText (i).getDoubleValue(), v))
                    {
                        found = true;

                        if (combo.getSelectedItemIndex() != i)
                            combo.setSelectedItemIndex (i, juce::dontSendNotification);
                    }

                if (! found)
                    combo.setText (sliderText (v), juce::dontSendNotification);   // a stored value that is not a step

                shownId[index] = combo.getSelectedId();   // what this component last put there
            }

            /** A choice was made in drop-down `index` that the slider has not heard about (ComboBox notifies later):
                its selected item is not the one this component last put there (as Task 9's Select does). */
            bool pickPending (size_t index) const
            {
                return (index == 0 ? comboA : comboB).getSelectedId() != shownId[index];
            }

            /** A person's change is final (the end of a drag, a key, the wheel, a typed or chosen value): write it. */
            void commit()
            {
                const auto values = currentValues();

                if (values == synced)
                    return;

                synced = values;
                const auto value = shownValue();
                validateNow();   // index.tsx:48-50
                write (value);   // last
            }

            /** SliderBlock.tsx:141-143, 162-164, 186: a drop-down choice. */
            void picked (size_t index)
            {
                auto& combo = index == 0 ? comboA : comboB;

                if (combo.getSelectedItemIndex() < 0)
                    return;

                shownId[index] = combo.getSelectedId();   // the pick has arrived: nothing is in flight

                const auto v = combo.getText().getDoubleValue();
                auto values = currentValues();

                if (values.size() > 1)
                {
                    values[index] = v;
                    std::sort (values.begin(), values.end());
                }
                else
                {
                    values = { v };
                }

                setThumbs (values);
                typedOver.reset();
                showControls();
                commit();   // last: the write may lead the host to rebuild the panel
            }

            /** The text of value box `index` was committed (SliderBlock.tsx:41-47, 206-214, 227-229). */
            void typed (int index)
            {
                auto& box = index == 0 ? boxA : boxB;
                const auto text = box.getText().trim();
                const auto numeric = text.isEmpty() || (text.containsOnly ("0123456789.-+eE") && text.containsAnyOf ("0123456789"));

                if (! numeric)
                    return;   // Number (text) is NaN: the reference changes nothing and leaves the text

                const auto number = text.isEmpty() ? 0.0 : text.getDoubleValue();   // Number ("") is 0
                auto values = currentValues();

                if (range && values.size() > 1)
                    values[(size_t) index] = number;
                else
                    values = { number };

                setThumbs (values);
                typedOver.reset();

                if (currentValuesOfSlider() != values)
                    typedOver = values;

                showControls();
                commit();   // last: the write may lead the host to rebuild the panel
            }

            juce::Slider slider;
            juce::Label title, boxA, boxB, error, minLabel, maxLabel;
            bool badBox[2] { false, false };
            juce::ComboBox comboA, comboB;
            std::vector<double> synced;
            std::optional<std::vector<double>> typedOver;   // set while the numbers differ from what the thumbs can show
            juce::String comboKeys[2];
            int shownId[2] { 0, 0 };   // the item id this component last selected in each drop-down
            juce::var defaultValue;
            double minValue = 0.0, maxValue = 100.0, interval = 1.0;
            int shownHeader = sliderHeader;
            bool range = false, discrete = false, dragging = false, primed = false, shownStreaming = false;
        };
    }

    void registerSliderComponents (ComponentRegistry& registry)
    {
        registry.add (standardComponent ("Slider", {}, [] { return std::make_unique<SliderComponent>(); }));
    }
}
