#include "ChoiceTestHelpers.h"

using namespace openui;
using namespace openui::formtest;
using namespace openui::choicetest;

// Task 10: Slider (continuous, discrete, range, errors, pop-up).

namespace
{
    template <typename T>
    void fmAllInto (juce::Component* c, std::vector<T*>& out)
    {
        if (c == nullptr)
            return;

        if (auto* t = dynamic_cast<T*> (c))
            out.push_back (t);

        for (auto* child : c->getChildren())
            fmAllInto (child, out);
    }

    template <typename T>
    std::vector<T*> fmAll (juce::Component* c)  { std::vector<T*> out; fmAllInto (c, out); return out; }
}

struct SliderTests : juce::UnitTest
{
    SliderTests() : juce::UnitTest ("Sliders", "render") {}

    void runTest() override
    {
        beginTest ("Slider: dragging writes the value as a one-element list to its bound variable");
        {
            FmHarness h;
            h.load ("$v = [10]\nroot = Slider(\"v\", \"continuous\", 0, 100, 1, [10], \"Volume\", {}, $v)\n");
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr, "the Slider is a juce::Slider");

            if (slider != nullptr)
            {
                expectEquals (slider->getValue(), 10.0, "shows the bound value");
                slider->onDragStart();
                slider->setValue (40.0, juce::sendNotificationSync);
                expectEquals (chJson (h.state ("$v")), chJson (juce::var (juce::Array<juce::var> { 10.0 })), "nothing is written mid-drag");
                slider->onDragEnd();
                fmPump();
                h.panel.flushForTesting();
                expectEquals (chJson (h.state ("$v")), chJson (juce::var (juce::Array<juce::var> { 40.0 })), "the drag's end writes [40]");
            }
        }

        beginTest ("Slider: a discrete slider with step 5 snaps, an unbound one writes formState under componentType slider");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"s\", \"discrete\", 0, 100, 5, [0])\n");
            auto* slider = fmFind<juce::Slider> (h.at ("s"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                slider->onDragStart();
                slider->setValue (37.0, juce::sendNotificationSync);
                slider->onDragEnd();
                fmPump();
                h.panel.flushForTesting();
                expectEquals (slider->getValue(), 35.0, "37 snaps to 35");
                expectEquals (chJson (chValue (h, "f", "s")), chJson (juce::var (juce::Array<juce::var> { 35.0 })));
                expectEquals (fmField (h.formState ("f"), "f", "s")["componentType"].toString(), juce::String ("slider"));
            }
        }

        beginTest ("Slider: a continuous slider never steps finer than 1 (SliderBlock.tsx:123)");
        {
            FmHarness h;
            h.load ("root = Slider(\"s\", \"continuous\", 0, 10, 0.25)\n");
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                slider->setValue (3.4, juce::dontSendNotification);
                expectEquals (slider->getValue(), 3.0, "interval is max(1, step)");
            }
        }

        beginTest ("Slider: a two-value defaultValue makes a two-thumb slider; the default is shown, never written (m3-rulings.md Ruling 16)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"s\", \"continuous\", 0, 100, 1, [20, 80])\n");
            auto* slider = fmFind<juce::Slider> (h.at ("s"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expect (slider->isTwoValue(), "two thumbs");
                expectEquals (slider->getMinValue(), 20.0);
                expectEquals (slider->getMaxValue(), 80.0);
            }

            expect (fmField (h.formState ("f"), "f", "s").isVoid(), "an untouched slider with a default has no formState entry");
        }

        beginTest ("Slider: a pass before the two-thumb notification keeps the thumb (async notification guard)");
        {
            FmHarness h;
            h.load ("$r = [20, 80]\nroot = Slider(\"r\", \"continuous\", 0, 100, 1, [20, 80], \"Range\", {}, $r)\n");
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr && slider->isTwoValue());

            if (slider != nullptr)
            {
                slider->setMinValue (30.0, juce::sendNotificationAsync);   // the thumb moved; its notification is posted
                h.patch ("root = Slider(\"r\", \"continuous\", 0, 100, 1, [20, 80], \"Range 2\", {}, $r)\n");
                expectEquals (slider->getMinValue(), 30.0, "a re-parse did not put the old value back");
                fmPump();
                h.panel.flushForTesting();
                expectEquals (chJson (h.state ("$r")), chJson (juce::var (juce::Array<juce::var> { 30.0, 80.0 })), "then the move is written");
            }
        }

        beginTest ("Slider: a stored value is not overwritten by the default, and a store change moves the thumb");
        {
            FmHarness h;
            h.load ("$v = [70]\nroot = Stack([Slider(\"v\", \"continuous\", 0, 100, 1, [10], \"V\", {}, $v), Button(\"Set\", @Set($v, [25]))])\n");
            auto* slider = fmFind<juce::Slider> (h.at ("root/children/0"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expectEquals (slider->getValue(), 70.0, "the bound value wins over defaultValue");
                fmClick (h, h.at ("root/children/1"));
                expectEquals (slider->getValue(), 25.0, "@Set moves the thumb");
            }
        }

        beginTest ("Slider: label falls back to name, min and max labels show, and the block is 86 high");
        {
            FmHarness h;
            h.load ("root = Slider(\"vol\", \"continuous\", 0, 1500)\n");
            auto* s = h.at ("root");
            expect (s != nullptr);

            if (s != nullptr)
            {
                expectEquals (s->getPreferredHeight (400), 86, "36 + 14 + 10 + 8 + 18");
                juce::StringArray texts;

                for (auto* child : s->getChildren())
                    if (auto* l = dynamic_cast<juce::Label*> (child))
                        texts.add (l->getText());

                expect (texts.contains ("vol"), "label falls back to name");
                expect (texts.contains ("0") && texts.contains ("1.5k"), "min and max labels: " + texts.joinIntoString ("|"));
            }
        }

        beginTest ("Slider discrete (m3-rulings.md Ruling 17a): the value control is a drop-down of min, min + step ... max (SliderBlock.tsx:131-199)");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"d\", \"discrete\", 0, 100, 25, [0])\n");
            auto combos = chCombos (h.at ("s"));
            expectEquals ((int) combos.size(), 1);

            if (combos.size() == 1)
            {
                expect (combos[0]->isVisible());
                expectEquals (chOptions (combos[0]), juce::String ("0,25,50,75,100"));
                expectEquals (combos[0]->getText(), juce::String ("0"));
                combos[0]->setSelectedId (3, juce::sendNotificationSync);
                fmPump();
                h.panel.flushForTesting();
                expectEquals (chJson (chValue (h, "f", "d")), chJson (juce::var (juce::Array<juce::var> { 50.0 })));
                expectEquals (fmFind<juce::Slider> (h.at ("s"))->getValue(), 50.0, "the thumb follows");
            }

            FmHarness c;
            c.load ("root = Slider(\"c\", \"continuous\", 0, 100, 25)\n");
            expect (chCombos (c.at ("root")).empty(), "a continuous slider has no drop-down");
        }

        beginTest ("Slider discrete range (m3-rulings.md Ruling 17a): the low list is below the high value, the high list above the low one");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"d\", \"discrete\", 0, 100, 25, [25, 75])\n");
            auto combos = chCombos (h.at ("s"));
            expectEquals ((int) combos.size(), 2);

            if (combos.size() == 2)
            {
                expectEquals (chOptions (combos[0]), juce::String ("0,25,50"), "options < 75");
                expectEquals (chOptions (combos[1]), juce::String ("50,75,100"), "options > 25");
                combos[1]->setSelectedId (5, juce::sendNotificationSync);   // 100
                fmPump();
                h.panel.flushForTesting();
                expectEquals (chJson (chValue (h, "f", "d")), chJson (juce::var (juce::Array<juce::var> { 25.0, 100.0 })));
                expectEquals (chOptions (combos[0]), juce::String ("0,25,50,75"), "the low list grew");
            }
        }

        beginTest ("Slider discrete: no value control while streaming (SliderBlock.tsx:126-129), and a pick in flight survives a pass");
        {
            FmHarness s;
            s.panel.push ("root = Slider(\"d\", \"discrete\", 0, 100, 25, [0])\n");
            s.panel.flushForTesting();
            expect (chCombos (s.at ("root")).empty(), "hidden while streaming");

            FmHarness h;
            h.load ("$d = [0]\nroot = Slider(\"d\", \"discrete\", 0, 100, 25, [0], \"D\", {}, $d)\n");
            auto combos = chCombos (h.at ("root"));
            expectEquals ((int) combos.size(), 1);

            if (combos.size() == 1)
            {
                combos[0]->setSelectedId (4, juce::sendNotificationAsync);   // 75: shown now, announced later
                h.patch ("root = Slider(\"d\", \"discrete\", 0, 100, 25, [0], \"D2\", {}, $d)\n");
                expectEquals (combos[0]->getText(), juce::String ("75"), "a pass did not put the old choice back");
                fmPump();
                h.panel.flushForTesting();
                expectEquals (chJson (h.state ("$d")), chJson (juce::var (juce::Array<juce::var> { 75.0 })), "then it is written");
            }
        }

        beginTest ("Slider errors (m3-rulings.md Ruling 17b): out of range keeps the typed number, shows the reference's message, grows the header by 18");
        {
            FmHarness h;
            h.load ("$e = [10]\nroot = Slider(\"e\", \"continuous\", 0, 100, 1, [10], \"E\", {}, $e)\n");
            auto* s = h.at ("root");
            auto* error = chLabel (s, "error");
            expect (error != nullptr, "an error label exists");

            if (error != nullptr)
            {
                expect (! error->isVisible(), "none while valid");
                expectEquals (s->getPreferredHeight (400), 86);
                chTypeInto (h, chLabel (s, "boxA"), "150");
                expectEquals (chJson (h.state ("$e")), chJson (juce::var (juce::Array<juce::var> { 150.0 })), "the typed number is stored (SliderBlock.tsx:229)");
                expect (error->isVisible());
                expectEquals (error->getText(), juce::String ("Value must be between 0 and 100"));
                expectEquals (s->getPreferredHeight (400), 104, "60 header + 8 + 10 + 8 + 18");
                expectEquals (chLabel (s, "boxA")->getText(), juce::String ("150"), "the box keeps what was typed");
                expectEquals (fmFind<juce::Slider> (s)->getValue(), 100.0, "the thumb stops at the end");
                chTypeInto (h, chLabel (s, "boxA"), "50");
                expect (! error->isVisible(), "typing a valid number clears it");
                expectEquals (s->getPreferredHeight (400), 86);
                chTypeInto (h, chLabel (s, "boxA"), "abc");
                expectEquals (chJson (h.state ("$e")), chJson (juce::var (juce::Array<juce::var> { 50.0 })), "not a number: no change (SliderBlock.tsx:45)");
            }
        }

        beginTest ("Slider errors: a range with min above max says \"Min must be less than max\" and stores the typed pair unsorted");
        {
            FmHarness h;
            h.load ("$r = [20, 80]\nroot = Slider(\"r\", \"continuous\", 0, 100, 1, [20, 80], \"R\", {}, $r)\n");
            auto* s = h.at ("root");
            chTypeInto (h, chLabel (s, "boxA"), "90");
            expectEquals (chJson (h.state ("$r")), chJson (juce::var (juce::Array<juce::var> { 90.0, 80.0 })));
            auto* error = chLabel (s, "error");
            expect (error != nullptr && error->isVisible());

            if (error != nullptr)
                expectEquals (error->getText(), juce::String ("Min must be less than max"));

            chTypeInto (h, chLabel (s, "boxA"), "10");
            expect (error != nullptr && ! error->isVisible(), "back in order: no error");
            chTypeInto (h, chLabel (s, "boxB"), "150");

            if (error != nullptr)
                expectEquals (error->getText(), juce::String ("Value must be between 0 and 100"), "a max error shows when min is fine");
        }

        beginTest ("Slider popup (m3-rulings.md Ruling 17c): a value pop-up shows while dragging and goes at mouse-up");
        {
            FmHarness h (true);
            h.load ("root = Slider(\"p\", \"continuous\", 0, 100, 1, [10])\n");
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
            {
                expect (slider->getCurrentPopupDisplay() == nullptr, "none at rest");
                auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto make = [&] (juce::Point<float> p, bool dragged)
                {
                    return juce::MouseEvent (source, p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                             slider, slider, juce::Time::getCurrentTime(), { 30.0f, 10.0f }, juce::Time::getCurrentTime(), 1, dragged);
                };
                slider->mouseDown (make ({ 30.0f, 10.0f }, false));
                slider->mouseDrag (make ({ 150.0f, 10.0f }, true));
                expect (slider->getCurrentPopupDisplay() != nullptr, "a pop-up while dragging");
                slider->mouseUp (make ({ 150.0f, 10.0f }, true));
                fmPump (300);
                expect (slider->getCurrentPopupDisplay() == nullptr, "gone after the drag");
            }
        }

        beginTest ("Fix 1: a discrete drop-down shows the value the thumb has: at mount, after a drag, and after @Set");
        {
            FmHarness h;
            h.load ("$d = [50]\nroot = Stack([Slider(\"d\", \"discrete\", 0, 100, 25, [50], \"D\", {}, $d), Button(\"Set\", @Set($d, [25]))])\n");
            auto combos = chCombos (h.at ("root/children/0"));
            expectEquals ((int) combos.size(), 1);

            if (combos.size() == 1)
            {
                expectEquals (combos[0]->getText(), juce::String ("50"), "mount");
                auto* slider = fmFind<juce::Slider> (h.at ("root/children/0"));
                slider->onDragStart();
                slider->setValue (75.0, juce::sendNotificationSync);
                slider->onDragEnd();
                fmPump();
                h.panel.flushForTesting();
                expectEquals (combos[0]->getText(), juce::String ("75"), "after a drag");
                fmClick (h, h.at ("root/children/1"));
                expectEquals (combos[0]->getText(), juce::String ("25"), "after @Set");
                expectEquals (combos[0]->getSelectedItemIndex(), 1);
            }

            FmHarness r;
            r.load ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"d\", \"discrete\", 0, 100, 25, [25, 75])\n");
            auto two = chCombos (r.at ("s"));
            expectEquals ((int) two.size(), 2);

            if (two.size() == 2)
            {
                expectEquals (two[0]->getText(), juce::String ("25"), "range low at mount");
                expectEquals (two[1]->getText(), juce::String ("75"), "range high at mount");
            }
        }

        // m3-rulings.md Ruling 21: a partly streamed range (max 1 on its way to 100) never destroys a stored value.
        beginTest ("Slider range: an unbound slider set to 42 keeps 42 while the rest of its statement streams in");
        {
            FmHarness h;
            const juce::String program ("root = Form(\"f\", Buttons([]), [s])\ns = Slider(\"s\", \"continuous\", 0, 100, 1, [10], \"Level\")\n");
            bool set = false;

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();
                auto* slider = fmFind<juce::Slider> (h.at ("s"));

                if (! set && slider != nullptr && program.substring (0, i + 1).endsWith ("0, 100,"))
                {
                    slider->onDragStart();
                    slider->setValue (42.0, juce::sendNotificationSync);
                    slider->onDragEnd();
                    fmPump();
                    h.panel.flushForTesting();
                    set = true;
                }
            }

            h.panel.end();
            h.panel.flushForTesting();
            auto* slider = fmFind<juce::Slider> (h.at ("s"));
            expect (set && slider != nullptr);

            if (slider != nullptr)
                expectEquals (slider->getValue(), 42.0, "the widget shows 42");

            expectEquals (chJson (chValue (h, "f", "s")), chJson (juce::var (juce::Array<juce::var> { 42.0 })), "the field holds 42");
        }

        beginTest ("Slider range: a bound variable holding 42 before the slider streams in is never overwritten");
        {
            FmHarness h;
            const juce::String program ("$v = [42]\nroot = Slider(\"v\", \"continuous\", 0, 100, 1, [10], \"Level\", {}, $v)\n");
            juce::String firstBad;

            for (int i = 0; i < program.length(); ++i)
            {
                h.panel.push (program.substring (i, i + 1));
                h.panel.flushForTesting();

                if (firstBad.isEmpty() && program.substring (0, i + 1).contains ("[42]\n") && chJson (h.state ("$v")) != "[42]")
                    firstBad = "char " + juce::String (i) + ": " + chJson (h.state ("$v"));
            }

            h.panel.end();
            h.panel.flushForTesting();
            expectEquals (firstBad, juce::String(), "the store keeps 42 through the stream");
            auto* slider = fmFind<juce::Slider> (h.at ("root"));
            expect (slider != nullptr);

            if (slider != nullptr)
                expectEquals (slider->getValue(), 42.0, "the widget shows 42");
        }

        beginTest ("Slider range: a range that shrinks clamps only the display; widening it shows the stored 42 in that same pass");
        {
            FmHarness h;
            const auto slider = [] (int max)
            {
                return "root = Slider(\"v\", \"continuous\", 0, " + juce::String (max) + ", 1, [10], \"Level\", {}, $v)\n";
            };

            h.load ("$v = [42]\n" + slider (100));
            auto* shown = fmFind<juce::Slider> (h.at ("root"));
            expect (shown != nullptr);

            if (shown != nullptr)
            {
                expectEquals (shown->getValue(), 42.0, "mounted at 42");
                h.patch (slider (10));
                shown = fmFind<juce::Slider> (h.at ("root"));
                expectEquals (shown->getValue(), 10.0, "max 10 shows the thumb clamped");
                expectEquals (chJson (h.state ("$v")), juce::String ("[42]"), "the store keeps 42 (m3-rulings.md Ruling 21)");
                h.patch (slider (100));
                shown = fmFind<juce::Slider> (h.at ("root"));
                expectEquals (shown->getValue(), 42.0, "42 shows again as soon as the range allows it");
                expectEquals (chJson (h.state ("$v")), juce::String ("[42]"));
            }
        }

        // Fix round 1 (Task 0.2): the error text and the box outline are the theme's danger tokens, after a theme switch too.
        beginTest ("Slider error: text and outline follow the theme (danger tokens) after a switch");
        {
            for (const auto th : { theme::Theme::dark, theme::Theme::highContrast, theme::Theme::light })
            {
                FmHarness h;
                h.load ("root = Slider(\"r\", \"continuous\", 0, 100, 1, [80, 20], \"Range\")\n");
                h.panel.setTheme (th);
                h.panel.flushForTesting();
                const auto& danger = theme::tokensFor (th).danger;
                juce::Label* errorLabel = nullptr;
                bool outlined = false;

                for (auto* l : fmAll<juce::Label> (h.at ("root")))
                {
                    if (l->getComponentID() == "error")
                        errorLabel = l;
                    else if (l->findColour (juce::Label::outlineColourId) == danger.accent)
                        outlined = true;
                }

                expect (errorLabel != nullptr && errorLabel->isVisible(), "a reversed range shows its error line");

                if (errorLabel != nullptr)
                    expect (errorLabel->findColour (juce::Label::textColourId) == danger.ink, "the error text is danger.ink of the current theme");

                expect (outlined, "a box is outlined in danger.accent of the current theme");
            }
        }
    }
};

static SliderTests sliderTests;
