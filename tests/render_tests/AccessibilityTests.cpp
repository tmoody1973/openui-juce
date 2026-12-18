#include "FormTestHarness.h"
#include "ChoiceTestHelpers.h"
#include "GalleryCatalog.h"

using namespace openui;
using namespace openui::formtest;

// Task 11, design 6.14: every control gets a title, tab order follows the tree, input controls want focus.

struct AccessibilityTests : juce::UnitTest
{
    AccessibilityTests() : juce::UnitTest ("Accessibility", "render") {}

    static int orderOf (FmHarness& h, const juce::String& address)
    {
        auto* c = h.at (address);
        return c != nullptr ? c->getExplicitFocusOrder() : -1;
    }

    void runTest() override
    {
        beginTest ("a11y title: the control's label, else its placeholder, else its field name, else its statement name");
        {
            FmHarness h;
            h.load ("root = Stack([f, e, x])\n"
                    "f = Form(\"f\", Buttons([send]), [a, b, c, d])\n"
                    "a = FormControl(\"Email address\", ai)\n"
                    "ai = Input(\"email\", \"you@example.com\")\n"
                    "b = Input(\"nick\", \"Nickname\")\n"
                    "c = Slider(\"vol\", \"continuous\", 0, 10, 1, [1], \"Volume\")\n"
                    "d = Input(\"user\")\n"
                    "e = Stack([Input(\"zed\")])\n"
                    "x = TextContent(\"hi\")\n"
                    "send = Button(\"Send\")\n");
            expectEquals (h.at ("a")->getTitle(), juce::String ("Email address"), "FormControl: its label");
            expectEquals (h.at ("send")->getTitle(), juce::String ("Send"), "Button: its label");
            expectEquals (h.at ("c")->getTitle(), juce::String ("Volume"), "Slider: its label");
            expectEquals (h.at ("b")->getTitle(), juce::String ("Nickname"), "Input with a placeholder: the placeholder");
            expectEquals (h.at ("d")->getTitle(), juce::String ("user"), "no label or placeholder: the field's name prop, not the statement name (m3-rulings.md Ruling 22)");
            expectEquals (h.at ("x")->getTitle(), juce::String ("x"), "nothing else at all: the statement name, last");
            expectEquals (h.at ("e/children/0")->getTitle(), juce::String ("zed"), "unnamed, nothing else: the field name");
            expectEquals (h.at ("ai")->getTitle(), juce::String ("Email address"), "an Input in a FormControl: that label");

            h.patch ("a = FormControl(\"Work email\", ai)\n");
            expectEquals (h.at ("ai")->getTitle(), juce::String ("Work email"), "a new label reaches the Input it labels");
        }

        beginTest ("a11y inner titles: the focusable widget a screen reader announces carries the title, group items their own label");
        {
            FmHarness h;
            h.load ("root = Form(\"f\", Buttons([]), [a, t, s, v, g])\n"
                    "a = FormControl(\"Email address\", ai)\n"
                    "ai = Input(\"email\", \"you@example.com\")\n"
                    "t = FormControl(\"Notes\", ti)\n"
                    "ti = TextArea(\"notes\", \"Write here\")\n"
                    "s = FormControl(\"Colour\", si)\n"
                    "si = Select(\"colour\", [SelectItem(\"red\", \"Red\")], \"Pick one\")\n"
                    "v = Slider(\"vol\", \"continuous\", 0, 10, 1, [1], \"Volume\")\n"
                    "g = CheckBoxGroup(\"topics\", [CheckBoxItem(\"News\", \"x\", \"news\"), CheckBoxItem(\"Tips\", \"y\", \"tips\")])\n");
            expectEquals (fmEditor (h.at ("ai"))->getTitle(), juce::String ("Email address"), "Input's editor");
            expectEquals (fmEditor (h.at ("ti"))->getTitle(), juce::String ("Notes"), "TextArea's editor");
            expectEquals (fmCombo (h.at ("si"))->getTitle(), juce::String ("Colour"), "Select's combo box");
            expectEquals (fmFind<juce::Slider> (h.at ("v"))->getTitle(), juce::String ("Volume"), "Slider");
            const auto items = openui::choicetest::chButtons (h.at ("g"));
            expectEquals ((int) items.size(), 2);

            if (items.size() == 2)
            {
                expectEquals (items[0]->getTitle(), juce::String ("News"), "first item: its own label");
                expectEquals (items[1]->getTitle(), juce::String ("Tips"), "second item: its own label");
            }

            expectEquals (h.at ("g")->getTitle(), juce::String ("topics"), "the group keeps its own title (its field name, m3-rulings.md Ruling 22)");
            h.patch ("a = FormControl(\"Work email\", ai)\nv = Slider(\"vol\", \"continuous\", 0, 10, 1, [1], \"Loudness\")\n");
            expectEquals (fmEditor (h.at ("ai"))->getTitle(), juce::String ("Work email"), "a changed label reaches the inner editor");
            expectEquals (fmFind<juce::Slider> (h.at ("v"))->getTitle(), juce::String ("Loudness"), "and the inner slider");
        }

        beginTest ("a11y focus: every control that takes input wants keyboard focus");
        {
            FmHarness h;
            h.load (gallery::sampleFormProgram());
            auto* name = fmEditor (h.at ("nameInput"));
            auto* slider = fmFind<juce::Slider> (h.at ("volume"));
            expect (name != nullptr && name->getWantsKeyboardFocus(), "text Input");
            expect (slider != nullptr && slider->getWantsKeyboardFocus(), "Slider");

            for (const auto* address : { "topics", "plan", "send", "reset" })
                if (auto* b = fmFind<juce::Button> (h.at (address)))
                    expect (b->getWantsKeyboardFocus(), juce::String (address) + " button");
                else
                    expect (false, juce::String (address) + " has a button");
        }

        beginTest ("a11y tab: from the last field Tab lands on Send, then Reset (m3-rulings.md Ruling 20: layout order)");
        {
            FmHarness h (true);
            h.load (gallery::sampleFormProgram());
            const auto radios = openui::choicetest::chButtons (h.at ("plan"));
            auto* send = fmFind<juce::Button> (h.at ("send"));
            auto* reset = fmFind<juce::Button> (h.at ("reset"));
            expect (! radios.empty() && send != nullptr && reset != nullptr && h.window.getPeer() != nullptr);

            if (! radios.empty() && send != nullptr && reset != nullptr && h.window.getPeer() != nullptr)
            {
                radios.back()->grabKeyboardFocus();
                expect (radios.back()->hasKeyboardFocus (false));
                h.window.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey));
                expect (send->hasKeyboardFocus (false), "Tab from the last field lands on Send");
                h.window.getPeer()->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey));
                expect (reset->hasKeyboardFocus (false), "then Reset");
            }
        }

        beginTest ("a11y order: explicit focus order is the tree's visit order");
        {
            FmHarness h;
            h.load (gallery::sampleFormProgram());
            const char* inTreeOrder[] = { "root", "contact", "nameField", "nameInput", "emailField", "emailInput", "volumeField",
                                          "volume", "topicsField", "topics", "planField", "plan", "send", "reset", "status" };   // the Form lays fields out above its buttons
            int previous = 0;

            for (const auto* address : inTreeOrder)
            {
                const auto order = orderOf (h, address);
                expect (order > previous, juce::String (address) + " is after the one before it (" + juce::String (order) + " vs " + juce::String (previous) + ")");
                previous = order;
            }

            h.patch ("status = TextContent(\"changed\")\nextra = TextContent(\"x\")\nroot = Stack([extra, contact, status])\n");
            expect (orderOf (h, "extra") < orderOf (h, "contact"), "a reordered tree renumbers");
            expect (orderOf (h, "contact") < orderOf (h, "status"), "and the rest follow it");
        }
    }
};

static AccessibilityTests accessibilityTests;
