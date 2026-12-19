#include "../../apps/sixteen/SignalPathPanel.h"
#include "../../apps/sixteen/MasterCard.h"
#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include "FormTestHarness.h"

#include <vector>

// Task 12b (decision 024): the app-drawn parts around the generated rack, from the approved mockup (docs/mockups/light/4-rack):
// the Signal path panel, the Master card, the empty-slot row and its menu. The routing always comes from the engine. Every
// editor here is built and never shown.
using namespace openui;
using Rows = std::vector<std::vector<juce::String>>;

namespace
{
    sixteen::RackDevice device (juce::String kind, int slot, int position, juce::String type = {}, juce::String heard = {})
    {
        sixteen::RackDevice d;
        d.kind = kind;
        d.slot = slot;
        d.device = kind == "pads" ? juce::String ("pads") : (kind == "synth" ? "synth" : "fx") + juce::String (slot);
        d.position = position;
        d.active = true;
        d.type = std::move (type);
        d.heard = std::move (heard);
        return d;
    }

    juce::String show (const Rows& rows)
    {
        juce::StringArray out;

        for (const auto& row : rows)
        {
            juce::StringArray keys;

            for (const auto& k : row)
                keys.add (k);

            out.add ("{" + keys.joinIntoString (", ") + "}");
        }

        return out.joinIntoString (" ");
    }

    /** A rack panel as a restored project would bring it: the pads, a bass synth and a delay (the mockup's rack). */
    juce::String rackPanel()
    {
        return transport::writeStoredMessage ("root = Stack([pads, bass, dly])\npads = Device(\"pads\", 1, [])\n"
                                              "bass = Device(\"synth\", 1, [])\ndly = Device(\"effect\", 1, [], \"Delay\")\n",
                                              {}, "sixteen@0.8.0");
    }

    SixteenEditor::Seams quietSeams()
    {
        SixteenEditor::Seams s;
        s.textFieldHasFocus = [] { return false; };
        s.liveConfig = [] { return std::optional<transport::TransportConfig>(); };   // no key, whatever the shell has
        return s;
    }
}

class SignalPathTests final : public juce::UnitTest
{
public:
    SignalPathTests() : juce::UnitTest ("Signal path", "sixteen") {}

    void runTest() override
    {
        rowsFollowTheRouting();
        diagnosticShowsUnderTheRows();
        slotsInUse();
        emptySlotNamesWhatIsFree();
        emptySlotMenu();
    }

private:
    void rowsFollowTheRouting()
    {
        beginTest ("signal path rows follow the routing");
        {
            const std::vector<sixteen::RackDevice> padsAlone { device ("pads", 1, 1) };
            expectEquals (show (sixteen::signalPathRows (padsAlone)), juce::String ("{1 Pads, Master}"), "pads alone");

            const std::vector<sixteen::RackDevice> synthIntoTwo { device ("pads", 1, 1), device ("synth", 1, 2),
                                                                  device ("effect", 1, 3, "EQ", "Synth 1"), device ("effect", 2, 4, "Compressor", "Fx 1") };
            expectEquals (show (sixteen::signalPathRows (synthIntoTwo)), juce::String ("{1 Pads, Master} {2 Synth, 3 EQ, 4 Compressor, Master}"),
                          "a synth into two effects");

            // The same through the real engine: an EQ told to take the pads, under the synth, hears the pads (effectHears).
            SixteenProcessor processor;
            processor.setDeviceActive ("effect", 1, true);
            processor.setDeviceEffectType (1, "EQ");
            expectEquals (processor.moveDevice ("effect", 1, 3, "Pads"), 3, "the EQ sits third and takes the pads");
            processor.getEngine().rebuildConnections();
            expectEquals (show (sixteen::signalPathRows (processor.toolRackHost().devices())), juce::String ("{1 Pads, 3 EQ, Master} {2 Synth, Master}"),
                          "an explicit Pads input, as the engine applied it");
        }
    }

    void diagnosticShowsUnderTheRows()
    {
        beginTest ("diagnostic shows under the rows");
        {
            SixteenProcessor processor;

            for (int fx = 1; fx <= 2; ++fx)
            {
                processor.setDeviceActive ("effect", fx, true);
                processor.moveDevice ("effect", fx, 2 + fx, "Pads");   // both take the pads: the lower one gets silence
            }

            processor.getEngine().rebuildConnections();
            const auto diagnostics = processor.getEngine().routingDiagnostics();
            expectEquals (diagnostics.size(), 1, "the engine refuses one input");

            sixteen::ui::SignalPathPanel panel;
            panel.setSize (218, 400);
            panel.refresh (processor.toolRackHost().devices(), diagnostics);
            expectEquals (panel.diagnosticText(), diagnostics.joinIntoString ("\n"), "the engine's words, as they are");
            expect (panel.diagnosticTop() >= panel.rowsBottom(), "under the last row");
            expect (panel.preferredHeight (218) > panel.diagnosticTop(), "the card is tall enough to show them");
        }
    }

    void slotsInUse()
    {
        beginTest ("slots in use counts active devices");
        {
            SixteenProcessor processor;   // a fresh instance has the pads and synth 1
            processor.setPanelSource (rackPanel());
            SixteenEditor editor (processor, quietSeams());
            editor.stopTimerForTesting();
            editor.panel().flushForTesting();
            formtest::fmPump();
            editor.tickForTesting();

            expectEquals (sixteen::slotsInUse (processor.toolRackHost().devices()), 3);
            expectEquals (editor.masterCard().slotsText(), juce::String ("3 of 12 device slots in use."));
            expect (editor.masterCard().isVisible() && editor.signalPath().isVisible(), "the right column shows with a rack");
            expect (editor.masterCard().getX() > editor.panel().getRight(), "beside the panel, not inside it");
            expectEquals (show (editor.signalPath().rows()), juce::String ("{1 Pads, Master} {2 Synth, 3 Delay, Master}"));

            editor.masterCard().volume().setValue (-6.0, juce::sendNotificationSync);
            expectWithinAbsoluteError ((double) *processor.parameters().getRawParameterValue ("master_volume"), -6.0, 0.01, "the knob is master_volume");
            editor.masterCard().limiter().setToggleState (false, juce::sendNotificationSync);
            expect (*processor.parameters().getRawParameterValue ("master_limiter") < 0.5f, "the switch is master_limiter");
        }
    }

    void emptySlotNamesWhatIsFree()
    {
        beginTest ("empty slot names what is free");
        {
            SixteenProcessor processor;
            processor.setPanelSource (rackPanel());
            SixteenEditor editor (processor, quietSeams());
            editor.stopTimerForTesting();
            editor.panel().flushForTesting();
            formtest::fmPump();
            editor.tickForTesting();

            auto& slot = editor.emptySlot();
            expect (slot.isVisible(), "shown under the rack");
            expectEquals (slot.label(), juce::String ("SLOT 4, EMPTY"));
            expectEquals (slot.text(), juce::String ("Ask for another device: 2 synths and 7 effects free."));
            auto* delay = editor.panel().reconciler().find ("dly");
            const auto delayBottom = delay != nullptr ? editor.getLocalArea (delay, delay->getLocalBounds()).getBottom() : 10000;
            expect (slot.getY() >= delayBottom && slot.getY() - delayBottom <= SixteenEditor::slotGap + 1, "just under the last device");
            expect (slot.getX() == editor.panel().getX() && slot.getRight() <= editor.signalPath().getX(), "as wide as the panel, left of the column");

            const std::vector<sixteen::RackDevice> oneSynth { device ("synth", 1, 1) };
            expectEquals (sixteen::freeSlotsText (oneSynth), juce::String ("Ask for another device: the drum pads, 2 synths and 8 effects free."));
        }
    }

    void emptySlotMenu()
    {
        beginTest ("empty slot menu lists the eight types and prefills without sending");
        {
            SixteenProcessor processor;
            processor.setPanelSource (rackPanel());
            SixteenEditor editor (processor, quietSeams());
            editor.stopTimerForTesting();
            editor.panel().flushForTesting();
            formtest::fmPump();
            editor.tickForTesting();

            auto& slot = editor.emptySlot();
            juce::StringArray items;
            auto menu = slot.menu();

            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                if (! it.getItem().isSeparator)
                    items.add (it.getItem().text);

            expectEquals (items.joinIntoString ("|"), juce::String (juce::CharPointer_UTF8 ("EQ|Compressor|Delay|Reverb|Chorus|Phaser|Drive|Limiter|Something else\xe2\x80\xa6")));

            const auto status = editor.statusStrip().statusText();
            const auto program = editor.panel().runtime().programText();
            const std::vector<std::pair<int, juce::String>> picks { { 1, "Add an EQ for " }, { 4, "Add a Reverb for " }, { 3, "Add a Delay for " },
                                                                    { 9, "Add a " } };

            for (const auto& [id, text] : picks)
            {
                slot.choose (id);
                expectEquals (editor.requestBar().field().getText(), text);
                expectEquals (editor.requestBar().field().getCaretPosition(), text.length(), "the cursor after the text");
            }

            formtest::fmPump();
            expectEquals (editor.statusStrip().statusText(), status, "nothing was sent");
            expectEquals (editor.panel().runtime().programText(), program, "the panel is as it was");
        }
    }
};

static SignalPathTests signalPathTests;
