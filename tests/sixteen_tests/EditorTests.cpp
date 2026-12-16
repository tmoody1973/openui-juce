#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include "FormTestHarness.h"

#include <vector>

// Task 7: Sixteen's window. Every editor here is built and never shown (no window, no desktop component). No test reads
// the environment's key: the live config always comes through the editor's Seams, and the recordings from the synthetic
// fixture under tests/.
using namespace openui;
using sixteen::RequestController;

namespace
{
    using Posts = std::vector<std::pair<int, int>>;

    juce::String fixture()
    {
        return juce::File (SIXTEEN_TEST_FIXTURES_DIR).getChildFile ("pads-synthetic.openui.txt").loadFileAsString();
    }

    RequestController::Recordings theFixture()
    {
        return [] (const juce::String& request) { return sixteen::findRecordingIn ({ fixture() }, request); };
    }

    /** The fixture's pads, then thousands of characters more, so a replay is still running long after the pads arrive. */
    RequestController::Recordings aLongReply()
    {
        return [] (const juce::String&)
        {
            auto stored = transport::parseStoredMessage (fixture());

            for (int i = 0; i < 400; ++i)
                stored.content << "\nfill" << i << " = \"" << juce::String::repeatedString ("x", 20) << "\"";

            return std::optional<transport::StoredMessage> (stored);
        };
    }

    SixteenEditor::Seams testSeams (Posts& posts, RequestController::Recordings recordings = {})
    {
        SixteenEditor::Seams s;
        s.padKeysActive = true;
        s.textFieldHasFocus = [] { return false; };   // headless, nothing has focus: the field itself must keep its keys
        s.post = [&posts] (int note, int velocity) { posts.emplace_back (note, velocity); };
        s.liveConfig = [] { return std::optional<transport::TransportConfig>(); };   // no key, whatever the shell has
        s.recordings = std::move (recordings);
        return s;
    }

    int countPads (juce::Component& c)
    {
        int n = dynamic_cast<audio::Pad*> (&c) != nullptr ? 1 : 0;

        for (auto* child : c.getChildren())
            n += countPads (*child);

        return n;
    }

    int pads (SixteenEditor& e)  { e.panel().flushForTesting(); return countPads (e.panel()); }

    /** As JUCE's peer delivers a key: to the focused component, then up its parents until one uses it. */
    bool dispatchKey (juce::Component& focused, const juce::KeyPress& key)
    {
        for (auto* c = &focused; c != nullptr; c = c->getParentComponent())
            if (c->keyPressed (key))
                return true;

        return false;
    }

    /** Every text the strip shows, in order. */
    struct StripWatch final : private juce::Label::Listener
    {
        explicit StripWatch (sixteen::ui::StatusStrip& s) : label (s.statusLabel())  { label.addListener (this); }
        ~StripWatch() override  { label.removeListener (this); }

        juce::Label& label;
        juce::StringArray seen;

    private:
        void labelTextChanged (juce::Label* l) override  { seen.add (l->getText()); }
    };

    const juce::String noKey { "No key set. Set SIXTEEN_API_KEY and restart Sixteen." };
}

class EditorTests final : public juce::UnitTest
{
public:
    EditorTests() : juce::UnitTest ("Sixteen window", "sixteen") {}

    void runTest() override
    {
        layout();
        enterBuilds();
        suggestionBuilds();
        escapeCancels();
        reopenRestores();
        typingNeverPlaysAPad();
        liveWithoutAKey();
    }

private:
    void layout()
    {
        beginTest ("layout matches the mockup");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));

        expectEquals (editor.getWidth(), 960);
        expectEquals (editor.getHeight(), 640);
        expect (editor.isResizable(), "resizable");

        if (auto* limits = editor.getConstrainer())
        {
            expectEquals (limits->getMinimumWidth(), 960, "minimum width");
            expectEquals (limits->getMinimumHeight(), 640, "minimum height");
        }
        else
        {
            expect (false, "a constrainer sets the minimum");
        }

        expect (editor.statusStrip().getBounds() == juce::Rectangle<int> (0, 0, 960, 48), "strip: " + editor.statusStrip().getBounds().toString());
        expect (editor.requestBar().getBounds() == juce::Rectangle<int> (0, 576, 960, 64), "bar: " + editor.requestBar().getBounds().toString());
        expect (editor.panel().getBounds() == juce::Rectangle<int> (24, 68, 912, 488), "panel, 20 x 24 px in: " + editor.panel().getBounds().toString());
        expect (editor.emptyPanel().isVisible() && editor.emptyPanel().getBounds() == editor.panel().getBounds(), "the empty state covers the panel");
        expect (editor.requestBar().field().getHeight() == 44, "a 44 px field");
        expectEquals (editor.requestBar().field().getTextToShowWhenEmpty(), juce::String ("Give me sixteen pads with a drum kit"));
        expectEquals (editor.statusStrip().statusText(), juce::String ("Idle"));
        expect (! editor.statusStrip().isStreaming(), "the square is hollow while idle");

        // R14: the mark from apps/sixteen/brand/sixteen-mark.svg, parsed (a 1000 x 1000 grid of 16 pads).
        if (const auto* mark = editor.statusStrip().brandMark())
            expect (mark->getDrawableBounds() == juce::Rectangle<float> (0.0f, 0.0f, 1000.0f, 1000.0f), "the mark's bounds: " + mark->getDrawableBounds().toString());
        else
            expect (false, "the strip has the brand mark");

        // R15: the request field's own border (.ask input), and no theme background or outline under it.
        const auto& t = openui::theme::themeOf (editor.requestBar().field());
        const auto idle = editor.requestBar().field().outline (false), focused = editor.requestBar().field().outline (true);
        expect (idle.colour == t.hairline && idle.thickness == 1.0f && idle.radius == 3.0f, "1 px hairline, 3 px corners");
        expect (focused.colour == t.accent && focused.thickness == 1.5f && focused.radius == 3.0f, "1.5 px accent when focused");
        expect (editor.requestBar().field().findColour (juce::TextEditor::backgroundColourId).isTransparent()
                && editor.requestBar().field().findColour (juce::TextEditor::outlineColourId).isTransparent()
                && editor.requestBar().field().findColour (juce::TextEditor::focusedOutlineColourId).isTransparent(),
                "the look and feel draws no fill or outline of its own");

        formtest::fmPump (100);   // a few 30 Hz ticks
        expectEquals (editor.statusStrip().tempoText(), juce::String ("92"), "the tempo from seq_tempo");

        editor.setSize (1280, 800);
        expect (editor.requestBar().getBounds() == juce::Rectangle<int> (0, 736, 1280, 64), "the bar stays at the bottom");
        expect (editor.panel().getBounds() == juce::Rectangle<int> (24, 68, 1232, 648), "the panel fills the middle");
    }

    void enterBuilds()
    {
        beginTest ("enter builds and the strip follows");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts, theFixture()));
        StripWatch watch (editor.statusStrip());
        expect (editor.requestController().mode() == RequestController::Mode::replay, "Replay with no key");

        auto& field = editor.requestBar().field();

        for (auto c : juce::String ("Give me sixteen pads with a drum kit"))
            expect (field.keyPressed (juce::KeyPress (0, juce::ModifierKeys(), c)), "the field types");

        expect (posts.empty(), "typing played nothing");
        expect (field.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "Enter is the field's");
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().statusText() == "Done"; }, 20000), "the strip reads Done");

        expect (! watch.seen.isEmpty() && watch.seen[0].startsWith ("Streaming"), "starts Streaming: " + watch.seen.joinIntoString (" | "));
        bool counted = false;

        for (const auto& s : watch.seen)
            counted = counted || (s.startsWith ("Streaming, ") && s.endsWith (" of 16 pads"));

        expect (counted, "counts the pads: " + watch.seen.joinIntoString (" | "));
        expectEquals (watch.seen[watch.seen.size() - 1], juce::String ("Done"));
        expect (! editor.statusStrip().isStreaming(), "the square is hollow again");
        expectEquals (pads (editor), 16);
        expect (! editor.emptyPanel().isVisible(), "the empty state is gone");
    }

    void suggestionBuilds()
    {
        beginTest ("the suggestion key fills the field and builds");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts, theFixture()));
        StripWatch watch (editor.statusStrip());

        editor.emptyPanel().suggestionKey().triggerClick();
        expect (formtest::fmWaitFor ([&] { return ! watch.seen.isEmpty(); }), "the strip moved");
        expectEquals (editor.requestBar().field().getText(), juce::String ("Give me sixteen pads with a drum kit"));
        expect (watch.seen[0].startsWith ("Streaming"), "Streaming: " + watch.seen.joinIntoString (" | "));
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().statusText() == "Done"; }, 20000), "then Done");
        expectEquals (pads (editor), 16);
    }

    void escapeCancels()
    {
        beginTest ("escape cancels");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts, aLongReply()));

        // Escape in the editor.
        editor.requestBar().buildKey().triggerClick();   // the field is empty: Build sends nothing
        formtest::fmPump();
        expectEquals (editor.statusStrip().statusText(), juce::String ("Idle"), "an empty request sends nothing");

        editor.requestBar().field().setText ("Give me sixteen pads with a drum kit");
        editor.requestBar().buildKey().triggerClick();
        expect (formtest::fmWaitFor ([&] { return pads (editor) > 0; }, 20000), "pads arrive");
        expect (editor.statusStrip().isStreaming(), "still streaming");
        expect (editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Escape is the editor's");
        const auto shown = pads (editor);
        expect (! editor.statusStrip().isStreaming(), "not streaming");
        expectEquals (editor.statusStrip().statusText(), juce::String ("Idle"));
        formtest::fmPump (300);
        expectEquals (pads (editor), shown, "the pads so far stay");
        expect (posts.empty(), "Escape played nothing");

        // Escape in the field.
        editor.requestBar().buildKey().triggerClick();
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().isStreaming() && pads (editor) > 0; }, 20000), "streaming again");
        expect (editor.requestBar().field().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Escape is the field's");
        expect (formtest::fmWaitFor ([&] { return ! editor.statusStrip().isStreaming(); }), "the field's Escape cancels");
        expectEquals (editor.statusStrip().statusText(), juce::String ("Idle"));
        expect (pads (editor) > 0, "the pads so far stay");
    }

    void reopenRestores()
    {
        beginTest ("reopen restores the panel");
        SixteenProcessor processor;
        processor.setPanelSource (fixture());
        Posts posts;
        int lookups = 0;
        SixteenEditor editor (processor, testSeams (posts, [&lookups] (const juce::String&)
                                                       { ++lookups; return std::optional<transport::StoredMessage>(); }));
        formtest::fmPump();
        expectEquals (pads (editor), 16);
        expectEquals (editor.statusStrip().statusText(), juce::String ("Restored"));
        expect (! editor.emptyPanel().isVisible(), "no empty state over a restored panel");
        expectEquals (lookups, 0, "no recording looked up");
        expect (! editor.requestController().liveAvailable(), "no connection: nothing to connect with");
        expect (editor.panel().diagnostics().empty(), "no diagnostics");
    }

    void typingNeverPlaysAPad()
    {
        beginTest ("typing never plays a pad");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        auto& field = editor.requestBar().field();
        const juce::KeyPress z ('z', juce::ModifierKeys(), 'z');   // as a peer delivers it: key code and character

        expect (dispatchKey (field, z), "the key was used");
        expect (posts.empty(), "no note posted");
        expectEquals (field.getText(), juce::String ("z"));
        expect (! editor.padActivity().isDown (1), "pad 1 not lit");

        // The same key with nothing focused inside the editor is pad 1: posted and lit.
        expect (editor.keyPressed (z), "the editor plays it");
        expect (posts == Posts { { 36, 100 } }, "pad 1's note");
        expect (editor.padActivity().isDown (1), "pad 1 lit");
        editor.focusLost (juce::Component::focusChangedDirectly);
        expect (posts == Posts { { 36, 100 }, { 36, 0 } }, "released when focus goes");
        expect (! editor.padActivity().isDown (1), "pad 1 dark again");
    }

    void liveWithoutAKey()
    {
        beginTest ("live without a key");
        {
            SixteenProcessor processor;
            Posts posts;
            SixteenEditor editor (processor, testSeams (posts));
            expect (editor.requestController().mode() == RequestController::Mode::replay, "Replay at open");
            expect (editor.statusStrip().replayKey().getToggleState() && ! editor.statusStrip().liveKey().getToggleState(), "Replay lit");

            editor.statusStrip().liveKey().triggerClick();
            formtest::fmPump();
            expectEquals (editor.statusStrip().statusText(), noKey);
            expect (editor.requestController().mode() == RequestController::Mode::replay, "still Replay: Live cannot run");
            expect (editor.statusStrip().replayKey().getToggleState(), "Replay still lit");
        }

        {
            // With a key (a config pointing at a port nothing listens on, never used): Live at open.
            SixteenProcessor processor;
            Posts posts;
            auto seams = testSeams (posts);
            seams.liveConfig = []
            {
                transport::TransportConfig c;
                c.format = transport::Format::claude;
                c.endpoint = juce::URL ("http://127.0.0.1:9/v1/messages");
                c.model = "test-model";
                c.key = "test-key";
                return std::optional<transport::TransportConfig> (c);
            };
            SixteenEditor editor (processor, std::move (seams));
            expect (editor.requestController().mode() == RequestController::Mode::live, "Live at open");
            expect (editor.statusStrip().liveKey().getToggleState(), "Live lit");

            editor.statusStrip().replayKey().triggerClick();
            formtest::fmPump();
            expect (editor.requestController().mode() == RequestController::Mode::replay, "Replay chosen");
            expect (editor.statusStrip().replayKey().getToggleState() && ! editor.statusStrip().liveKey().getToggleState(), "Replay lit");
        }
    }
};

static EditorTests editorTests;
