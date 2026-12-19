#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include "FormTestHarness.h"

// The rack and the panel that shows it (M7 part 2a final review): a host restore with the window open keeps the restored
// rack. Every editor here is built and never shown.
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
}

class RackPanelTests final : public juce::UnitTest
{
public:
    RackPanelTests() : juce::UnitTest ("Sixteen rack panel", "sixteen") {}

    void runTest() override
    {
        restoreKeepsTheRestoredRack();
        restoreKeepsARestoredDeviceOff();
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
};

static RackPanelTests rackPanelTests;
