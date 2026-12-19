#include "../../apps/sixteen/RackOrder.h"
#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include "FormTestHarness.h"

#include <map>

// The rack and the panel that shows it (M7 part 2a final review): a host restore with the window open keeps the restored
// rack; the cards follow the rack's order (header Up/Down and spoken position edits). Every editor here is built and never shown.
using namespace openui;

namespace
{
    SixteenEditor::Seams rackSeams()
    {
        SixteenEditor::Seams s;
        s.textFieldHasFocus = [] { return false; };
        s.liveConfig = [] { return std::optional<transport::TransportConfig>(); };   // no key, whatever the shell has
        return s;
    }

    void show (SixteenEditor& editor, const juce::String& program)
    {
        editor.panel().push (program);
        editor.panel().end();
        editor.panel().flushForTesting();
        formtest::fmPump();
    }

    juce::ValueTree panelNodeOf (SixteenProcessor& p)
    {
        juce::MemoryBlock state;
        p.getStateInformation (state);
        return juce::ValueTree::readFromData (state.getData(), state.getSize()).getChildWithName (dspcore::savedstate::panel);
    }

    const juce::String synthPanel ("root = Stack([bass])\nbass = Device(\"synth\", 1, [], null, \"Bass\")\n");
    const juce::String drumsPanel ("root = Stack([drums])\ndrums = Device(\"pads\", 1, [], null, \"Drums\")\n");

    /** A title, then a bass synth (synth 2, placed at 3) and a delay (effect 1, placed at 4) with `settings`. */
    juce::String rackPanel (const juce::String& settings = "{}")
    {
        return "root = Stack([title, bass, dly], \"column\")\ntitle = TextContent(\"Rack\")\n"
               "bass = Device(\"synth\", 2, [], null, \"Bass\")\ndly = Device(\"effect\", 1, [], \"Delay\", null, " + settings + ")\n";
    }

    audio::Device* deviceIn (SixteenEditor& editor, const char* statement)
    {
        return dynamic_cast<audio::Device*> (editor.panel().reconciler().find (statement));
    }

    juce::Button* buttonIn (juce::Component* c, const juce::String& text)
    {
        if (c == nullptr)
            return nullptr;

        if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == text)
            return b;

        for (auto* child : c->getChildren())
            if (auto* found = buttonIn (child, text))
                return found;

        return nullptr;
    }

    /** The card's top edge in the editor's coordinates: where it is drawn. */
    int topOf (SixteenEditor& editor, const char* statement)
    {
        auto* d = deviceIn (editor, statement);
        return d != nullptr ? editor.getLocalArea (d, d->getLocalBounds()).getY() : -1;
    }

    void settle (SixteenEditor& editor)
    {
        editor.tickForTesting();   // the editor's 30 Hz timer
        editor.panel().flushForTesting();
        formtest::fmPump();
        editor.panel().flushForTesting();
    }
}

class RackPanelTests final : public juce::UnitTest
{
public:
    RackPanelTests() : juce::UnitTest ("Sixteen rack panel", "sixteen") {}

    void runTest() override
    {
        restoreKeepsTheRestoredRack();
        restoreKeepsARestoredDeviceOff();
        rackOrderRule();
        upMovesTheCard();
        spokenPositionReordersTheCards();
    }

private:
    void restoreKeepsTheRestoredRack()
    {
        beginTest ("restore with the editor open keeps the restored rack");
        SixteenProcessor saved;   // a fresh rack has pads and synth 1 on
        auto edits = std::make_unique<juce::DynamicObject>();
        saved.applySettingChanges ("synth", 1, juce::var (edits.release()));   // marks synth 1's first mount as applied
        saved.setPanelSource (drumsPanel);                                     // a panel with no synth Device
        juce::MemoryBlock state;
        saved.getStateInformation (state);
        const auto savedFlags = panelNodeOf (saved);
        expect (savedFlags["editsApplied"].toString()[(int) dspcore::DeviceId::synth1] == '1', "the saved flag is set");

        SixteenProcessor processor;
        SixteenEditor editor (processor, rackSeams());
        show (editor, synthPanel);
        expect (processor.getEngine().isActive (dspcore::DeviceId::synth1), "the open panel's Device holds synth 1");

        processor.setStateInformation (state.getData(), (int) state.getSize());   // the host, while the editor is open
        editor.tickForTesting();
        editor.panel().flushForTesting();
        formtest::fmPump();

        expect (editor.panel().reconciler().find ("drums") != nullptr && editor.panel().reconciler().find ("bass") == nullptr,
                "the restored panel is shown");
        expect (processor.getEngine().isActive (dspcore::DeviceId::synth1), "synth 1 is still on, as the restored rack says");
        const auto flags = panelNodeOf (processor);
        expectEquals (flags["editsApplied"].toString(), savedFlags["editsApplied"].toString(), "editsApplied as saved");
        expectEquals (flags["removed"].toString(), savedFlags["removed"].toString(), "removed as saved");
    }

    void restoreKeepsARestoredDeviceOff()
    {
        beginTest ("restore with the editor open keeps a restored device off that the old panel had on");
        SixteenProcessor saved;
        saved.getEngine().setActive (dspcore::DeviceId::synth1, false);
        saved.setPanelSource (drumsPanel);
        juce::MemoryBlock state;
        saved.getStateInformation (state);

        SixteenProcessor processor;
        SixteenEditor editor (processor, rackSeams());
        show (editor, synthPanel);
        expect (processor.getEngine().isActive (dspcore::DeviceId::synth1), "on before the restore");

        processor.setStateInformation (state.getData(), (int) state.getSize());
        editor.tickForTesting();
        editor.panel().flushForTesting();
        formtest::fmPump();

        expect (! processor.getEngine().isActive (dspcore::DeviceId::synth1), "off, as the restored rack says");
    }

    void rackOrderRule()
    {
        beginTest ("rack order patch: Devices fill the places Devices held, in position order; other children keep theirs");
        const std::map<juce::String, int> at { { "a", 5 }, { "b", 2 }, { "c", 3 } };
        const auto positionOf = [&at] (const juce::String& name) { return at.count (name) > 0 ? at.at (name) : 0; };

        expectEquals (sixteen::rackOrderPatch ("root = Stack([t, a, x, b, c], \"column\")\nt = TextContent(\"T\")\n", positionOf),
                      juce::String ("root = Stack([t, b, x, c, a], \"column\")\n"));
        expectEquals (sixteen::rackOrderPatch ("x = 1\nroot = Stack([\n  a,\n  b\n])\n", positionOf),
                      juce::String ("root = Stack([\n  b,\n  a\n])\n"), "a list over several lines");
        expect (sixteen::rackOrderPatch ("root = Stack([b, c, a])\n", positionOf).isEmpty(), "in order: no patch");
        expect (sixteen::rackOrderPatch ("root = Card([a, b])\n", positionOf).isNotEmpty(), "any component's children list");
        expect (sixteen::rackOrderPatch ("root = a\n", positionOf).isEmpty(), "no children list: no patch");
        expect (sixteen::rackOrderPatch ("root = Stack([Stack([a, b])])\n", positionOf).isEmpty(), "only root's own children");
    }

    void upMovesTheCard()
    {
        beginTest ("Up moves the card above its neighbour and the saved panel source has the new order");
        SixteenProcessor processor;
        SixteenEditor editor (processor, rackSeams());
        show (editor, rackPanel());
        expect (processor.devicePosition ("synth", 2) == 3 && processor.devicePosition ("effect", 1) == 4, "bass at 3, delay at 4");
        expectLessThan (topOf (editor, "bass"), topOf (editor, "dly"), "the bass card is above the delay's");

        auto* up = buttonIn (deviceIn (editor, "dly"), "Up");
        expect (up != nullptr, "the delay's header has an Up key");

        if (up != nullptr)
            up->triggerClick();

        formtest::fmPump();
        settle (editor);

        expect (processor.devicePosition ("effect", 1) == 3 && processor.devicePosition ("synth", 2) == 4, "the delay moved up one place");
        expectLessThan (topOf (editor, "dly"), topOf (editor, "bass"), "and its card is now above the bass card");
        const auto saved = transport::parseStoredMessage (processor.panelSource()).content;
        expect (saved.contains ("root = Stack([title, dly, bass], \"column\")"), "the saved panel has the new order: " + saved);
        expect (saved.contains ("bass = Device(") && saved.contains ("dly = Device("), "and every statement");
    }

    void spokenPositionReordersTheCards()
    {
        beginTest ("a spoken position edit reorders the cards");
        SixteenProcessor processor;
        SixteenEditor editor (processor, rackSeams());
        show (editor, rackPanel());

        // "Move the delay to 2": a new reply writes the Device's position and leaves root as it was.
        const auto edit = juce::String ("dly = Device(\"effect\", 1, [], \"Delay\", null, {position: 2})\n");
        processor.beginReply();
        editor.panel().beginPatch();
        editor.panel().pushPatch (edit);
        processor.replyWroteDevices (edit);
        editor.panel().endPatch();
        editor.panel().flushForTesting();
        formtest::fmPump();
        settle (editor);

        expectEquals (processor.devicePosition ("effect", 1), 2, "the edit moved the delay to 2");
        expectLessThan (topOf (editor, "dly"), topOf (editor, "bass"), "its card moved above the bass card");
        expect (editor.panel().runtime().programText().contains ("root = Stack([title, dly, bass], \"column\")"),
                "the program's root has the new order: " + editor.panel().runtime().programText());
    }
};

static RackPanelTests rackPanelTests;
