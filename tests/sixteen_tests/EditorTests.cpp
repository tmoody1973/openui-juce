#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"
#include "../../apps/sixteen/SixteenPrompt.h"

#include "FormTestHarness.h"
#include "RecordedPanels.h"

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

    void collectPads (juce::Component& c, std::vector<audio::Pad*>& out)
    {
        if (auto* p = dynamic_cast<audio::Pad*> (&c))
            out.push_back (p);

        for (auto* child : c.getChildren())
            collectPads (*child, out);
    }

    /** Pixels in `area` of `image` that are visibly not `fill` (any channel more than 40 away). */
    int pixelsUnlike (const juce::Image& image, juce::Rectangle<int> area, juce::Colour fill)
    {
        int n = 0;

        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
            {
                const auto c = image.getPixelAt (x, y);

                if (std::abs (c.getRed() - fill.getRed()) > 40 || std::abs (c.getGreen() - fill.getGreen()) > 40
                    || std::abs (c.getBlue() - fill.getBlue()) > 40)
                    ++n;
            }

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

    const juce::String noKey { "No key set. Click Key to add one." };

    /** Every text a person or a screen reader can be shown in `c` and under it: labels, button text, tooltips, titles, fields. */
    void collectTexts (juce::Component& c, juce::StringArray& out)
    {
        if (auto* l = dynamic_cast<juce::Label*> (&c))       out.add (l->getText());
        if (auto* b = dynamic_cast<juce::Button*> (&c))      out.add (b->getButtonText());
        if (auto* t = dynamic_cast<juce::TextEditor*> (&c))  out.add (t->getText());
        if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (&c))  out.add (t->getTooltip());
        out.add (c.getTitle());
        out.add (c.getDescription());

        for (auto* child : c.getChildren())
            collectTexts (*child, out);
    }

    bool anyTextHolds (juce::Component& c, const juce::String& secret)
    {
        juce::StringArray texts;
        collectTexts (c, texts);

        for (const auto& t : texts)
            if (t.contains (secret))
                return true;

        return false;
    }

    /** A Label draws with drawFittedText over as many lines as its height holds (LookAndFeel_V2::drawLabel). True when its
        text, laid out at the label's width in the label's font, needs no more lines and no more height than that. */
    bool labelShowsWhole (const juce::Label& l)
    {
        juce::AttributedString s;
        s.append (l.getText(), l.getFont());
        juce::TextLayout layout;
        layout.createLayout (s, (float) l.getWidth());
        const auto linesShown = juce::jmax (1, (int) ((float) l.getHeight() / l.getFont().getHeight()));
        return l.getWidth() > 0 && layout.getNumLines() <= linesShown && layout.getHeight() <= (float) l.getHeight();
    }

    struct TempKeyFolder
    {
        TempKeyFolder() : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("sixteen-editor-keys", {}, false)) {}
        ~TempKeyFolder()  { folder.deleteRecursively(); }
        juce::File folder;
    };

    /** The editor builds Live's config itself, from a saved key in `folder` and an environment holding only `envKey`. */
    SixteenEditor::Seams keySeams (Posts& posts, const juce::File& folder, juce::String envKey = {})
    {
        auto s = testSeams (posts);
        s.liveConfig = nullptr;
        s.keyFolder = folder;
        s.environment = [envKey] (const juce::String& name) { return name == "SIXTEEN_API_KEY" ? envKey : juce::String(); };
        return s;
    }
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
        suggestionsListTheBundledRequests();
        longSuggestionsWrapToTwoLines();
        hostRestoreRedraws();
        hostRestoreOfNothingClears();
        escapeCancels();
        reopenRestores();
        typingNeverPlaysAPad();
        sequencerHitFlashesThePad();
        liveWithoutAKey();
        keyFieldSavesAndRemoves();
        environmentKeyWins();
        keyPanelTextIsWhole();
        secondWindowSeesTheKey();
        liveFailureKeepsTheEmptyState();
        padsFollowTheMockup();
        buildKeyFitsItsText();
        secondsCountersFollowLoads();
        synthKeyboardAndScope();
        effectsSurviveReopen();
        proseOnlyReplyShowsTheWords();
        proseAfterStatementsIsShown();
        codeFenceLinesAreNotShown();
        nextRequestClearsTheWords();
    }

private:
    /** Request 9 replayed from recordings/ over the panel the earlier requests left. */
    struct RecordedRig
    {
        explicit RecordedRig (const juce::String& shownAfter)
        {
            processor.setPanelSource (sixteen::testing::savedThrough (shownAfter));
            editor = std::make_unique<SixteenEditor> (processor, testSeams (posts, sixteen::findRecording));
            editor->stopTimerForTesting();
            editor->panel().flushForTesting();
            formtest::fmPump();
        }

        bool ask (const juce::String& request)
        {
            editor->requestController().build (request);
            return formtest::fmWaitFor ([this] { return editor->statusStrip().statusText() == "Done"; }, 20000);
        }

        SixteenProcessor processor;
        Posts posts;
        std::unique_ptr<SixteenEditor> editor;
    };

    void proseOnlyReplyShowsTheWords()
    {
        beginTest ("prose-only reply shows the model's words");
        RecordedRig r ("Bypass the delay");
        auto& editor = *r.editor;
        const auto before = editor.panel().runtime().programText();
        expect (r.ask ("Remove the synth"), "the 09c replay ends");

        const juce::String asked ("There are two synths on the panel, \"Bass\" (synth 1) and \"Bass 2\" (synth 2), so I haven't removed anything yet. "
                                  "Which one should go, or should I remove both? Once you say, I'll take that synth's Device out of the panel and "
                                  "leave everything else as it is.");
        auto& words = editor.replyWords();
        expectEquals (words.text(), asked);
        expect (words.isVisible(), "the words are on screen");
        expectEquals (words.getTooltip(), asked, "the whole text in the tooltip");
        expectEquals (editor.panel().runtime().programText(), before, "the panel is as it was");

        for (const auto& d : editor.panel().diagnostics())
            expect (! d.message.contains ("Which one should go"), "the words are not a diagnostic: " + d.message);

        // Near the request field, in the window: under the panel and above the bar, never over either.
        const auto area = words.getBounds();
        expect (area.getY() >= editor.panel().getBottom() && area.getBottom() <= editor.requestBar().getY(),
                "between the panel " + editor.panel().getBounds().toString() + " and the bar " + editor.requestBar().getBounds().toString()
                    + ": " + area.toString());
        expect (area.getHeight() >= 1 && area.getHeight() <= words.preferredHeight (area.getWidth()), "as tall as its lines: " + area.toString());
        expect (words.lineCount (area.getWidth()) <= sixteen::ui::ReplyWords::maxLines, "three lines at most");
    }

    void proseAfterStatementsIsShown()
    {
        beginTest ("prose after statements is shown and the panel still applies");
        RecordedRig r ("Add a bass synth and a delay after it,");
        auto& editor = *r.editor;
        expect (r.ask ("Move the delay before the synth's filter"), "the 09a replay ends");

        expectEquals (editor.replyWords().text(),
                      juce::String ("I took \"the synth\" to mean Bass 2 (synth 2), the one the delay already sits under. The delay now hears synth 2 "
                                    "before its filter. If you meant Bass (synth 1), tell me and I'll point it at \"Synth 1 pre-filter\" instead."));
        expect (editor.panel().runtime().programText().contains ("{input: \"Synth 2 pre-filter\"}"), "the delay statement merged");
        expect (formtest::fmWaitFor ([&] { return r.processor.effectSource (3).preFilter; }, 2000),   // the engine rebuilds its connections from a posted call
                "the delay hears synth 2 before its filter");
    }

    void codeFenceLinesAreNotShown()
    {
        beginTest ("code fence lines are not shown");
        RecordedRig r ("Add a bass synth and a delay after it,");
        expect (r.ask ("Move the delay before the synth's filter"), "the 09a replay ends");
        expect (! r.editor->replyWords().text().contains ("`"), "no fence: " + r.editor->replyWords().text());

        expectEquals (sixteen::replyWords ("```openui\nroot = Stack([a])\na = Card([])\n```\nAll set."), juce::String ("All set."));
        expectEquals (sixteen::replyWords ("Here it is:\n```\nroot = Stack([])\n```"), juce::String ("Here it is:"));
        expectEquals (sixteen::replyWords ("root = Stack([a])\na = Card([TextContent(\"two\nlines\")])"), juce::String(), "statements alone say nothing");
    }

    void nextRequestClearsTheWords()
    {
        beginTest ("next request clears the words");
        RecordedRig r ("Bypass the delay");
        auto& editor = *r.editor;
        expect (r.ask ("Remove the synth"), "the 09c replay ends");
        expect (editor.replyWords().text().isNotEmpty() && editor.replyWords().isVisible(), "the question shows");

        editor.requestController().build ("Add reverb to the drums");
        expect (editor.statusStrip().isStreaming(), "the next request started");
        expect (editor.replyWords().text().isEmpty() && ! editor.replyWords().isVisible(), "cleared as it starts");
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().statusText() == "Done"; }, 20000), "the 09d replay ends");
        expect (editor.replyWords().text().isEmpty() && ! editor.replyWords().isVisible(), "09d has no words: none show");
    }

    /** Request 6 across a window close and reopen: the effect Devices mount again and must not reset what the person set, and a
        restored Meter has its analysis values from the first frame. */
    void effectsSurviveReopen()
    {
        beginTest ("an effect Device mounted again after the window reopens keeps the person's settings");
        {
            SixteenProcessor processor;
            Posts posts;
            const auto program = "root = Stack([eq, comp, masterOut])\n" + sixteenEffectsProgram();
            const auto show = [&] (SixteenEditor& editor)
            {
                editor.panel().push (program);
                editor.panel().end();
                editor.panel().flushForTesting();
                formtest::fmPump();
            };
            auto* threshold = processor.parameters().getParameter ("fx2_p1");
            auto* mix = processor.parameters().getParameter ("fx1_mix");

            {
                SixteenEditor editor (processor, testSeams (posts));
                show (editor);
                expectEquals ((int) *processor.parameters().getRawParameterValue ("fx2_type"), 1, "a compressor");
                threshold->setValueNotifyingHost (0.3f);
                mix->setValueNotifyingHost (mix->convertTo0to1 (55.0f));
            }

            SixteenEditor reopened (processor, testSeams (posts));
            show (reopened);
            expect (reopened.panel().diagnostics().empty(), "no diagnostics: " + juce::String ((int) reopened.panel().diagnostics().size()));
            expectWithinAbsoluteError ((double) *processor.parameters().getRawParameterValue ("fx2_p1"), 0.3, 1.0e-6, "the threshold the person set");
            expectWithinAbsoluteError ((double) *processor.parameters().getRawParameterValue ("fx1_mix"), 55.0, 1.0e-3, "the EQ mix the person set");
        }

        beginTest ("a restored panel with a Meter and a Spectrum has no diagnostic on mount");
        {
            SixteenProcessor processor;
            processor.setPanelSource (transport::writeStoredMessage ("root = Stack([masterOut])\nmasterOut = Card([CardTitle(\"Output\"), meter, spectrum])\n"
                                                                     "meter = Meter($meter_peak_l, $meter_peak_r, \"Peak\")\nspectrum = Spectrum($spectrum)\n",
                                                                     {}, "sixteen@0.8.0"));
            Posts posts;
            SixteenEditor editor (processor, testSeams (posts));
            editor.panel().flushForTesting();   // no message loop: the editor's timer has not published yet
            juce::StringArray problems;

            for (const auto& d : editor.panel().diagnostics())
                problems.add (d.message);

            expect (problems.isEmpty(), "no diagnostics on the first frame: " + problems.joinIntoString ("; "));
            expect (dynamic_cast<audio::Meter*> (editor.panel().reconciler().find ("meter")) != nullptr, "the Meter is mounted");
            expect (dynamic_cast<audio::Spectrum*> (editor.panel().reconciler().find ("spectrum")) != nullptr, "the Spectrum is mounted");
        }
    }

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

        // R14: the lockup from apps/sixteen/brand/sixteen-lockup.svg, parsed (3000 x 1000), drawn as one cropped drawable:
        // the content box (grid 29 px tall) is ~169 x 31 px at the left padding, centred in the 48 px strip.
        if (const auto* lockup = editor.statusStrip().brandLockup())
            expect (lockup->getDrawableBounds() == juce::Rectangle<float> (0.0f, 0.0f, 3000.0f, 1000.0f), "the lockup's bounds: " + lockup->getDrawableBounds().toString());
        else
            expect (false, "the strip has the brand lockup");

        const auto drawn = editor.statusStrip().lockupArea();
        expect (std::abs (drawn.getX() - 24.0f) < 0.01f && std::abs (drawn.getWidth() - 169.0f) < 1.0f && std::abs (drawn.getHeight() - 31.0f) < 1.0f
                    && std::abs (drawn.getCentreY() - 24.0f) < 0.01f,
                "the lockup is ~169 x 31 at x 24, centred: " + drawn.toString());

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

        editor.emptyPanel().suggestionKeys().getFirst()->triggerClick();
        expect (formtest::fmWaitFor ([&] { return ! watch.seen.isEmpty(); }), "the strip moved");
        expectEquals (editor.requestBar().field().getText(), juce::String ("Give me sixteen pads with a drum kit"));
        expect (watch.seen[0].startsWith ("Streaming"), "Streaming: " + watch.seen.joinIntoString (" | "));
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().statusText() == "Done"; }, 20000), "then Done");
        expectEquals (pads (editor), 16);
    }

    void suggestionsListTheBundledRequests()
    {
        beginTest ("suggestions list the bundled requests in order");
        const auto stored = [] (const juce::String& request)
        {
            return transport::writeStoredMessage ("root = Stack([])\n", juce::JSON::parse ("{\"request\": \"" + request + "\"}"), "sixteen@0.8.0");
        };
        const auto requests = sixteen::bundledRequestsIn ({ stored ("Second"), stored ("First"), "not a stored message", stored ("Third") });
        expect (requests.size() >= 3 && requests[0] == "Second" && requests[1] == "First" && requests[2] == "Third",
                "in the order given, requests read from each context: " + juce::String ((int) requests.size()));

        // The window shows one key per bundled recording, labelled with the exact request, two to a row.
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        const auto bundled = sixteen::bundledRequests();
        auto& keys = editor.emptyPanel().suggestionKeys();
        expectEquals (keys.size(), (int) bundled.size(), "one key per bundled recording");
        expect (! bundled.empty() && bundled.front() == "Give me sixteen pads with a drum kit", "the first recording's request");

        for (int i = 0; i < keys.size(); ++i)
        {
            expectEquals (keys[i]->getButtonText(), bundled[(size_t) i]);
            expect (keys[i]->getWidth() == 288 && keys[i]->getHeight() == 48, "288 x 48: " + keys[i]->getBounds().toString());

            if (i % 2 == 1)
                expect (keys[i]->getX() - keys[i - 1]->getRight() == 2 && keys[i]->getY() == keys[i - 1]->getY(), "a 2 px gap in the row");

            if (i >= 2)
                expect (keys[i]->getY() - keys[i - 2]->getBottom() == 2 && keys[i]->getX() == keys[i - 2]->getX(), "a 2 px gap between rows");
        }

        // More keys than one row wrap in the same block, inside the panel.
        auto& empty = editor.emptyPanel();
        empty.setSuggestions ({ "a", "b", "c", "d", "e", "f", "g", "h", "i" });
        expectEquals (empty.suggestionKeys().size(), 9);
        const auto last = empty.suggestionKeys().getLast();
        expect (last->getX() == empty.suggestionKeys().getFirst()->getX() && empty.getLocalBounds().contains (last->getBounds()),
                "the ninth key opens the fifth row, inside the panel: " + last->getBounds().toString());
    }

    void longSuggestionsWrapToTwoLines()
    {
        beginTest ("long suggestion keys wrap to two lines inside the key");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        auto& empty = editor.emptyPanel();
        const juce::String longest[] = { "A bass synth, two detuned oscillators, slow attack", "Show me every sample with its tempo and key",
                                         "Give me sixteen pads with a drum kit" };
        empty.setSuggestions ({ longest[0], longest[1], longest[2] });

        for (int i = 0; i < 3; ++i)
        {
            auto* key = empty.suggestionKeys()[i];
            expect (key->textFitsWhole(), "fits in two lines: " + longest[i]);
            expect (key->getWidth() == 288 && key->getHeight() == 48, "still 288 x 48");
        }

        expect (juce::GlyphArrangement::getStringWidth (sixteen::ui::font (14.0f, 500), longest[0]) > 260.0f, "the first really needs a second line");
    }

    void hostRestoreRedraws()
    {
        beginTest ("host restore while the editor is open redraws the panel");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        expect (editor.emptyPanel().isVisible(), "empty at first");
        expectEquals (pads (editor), 0);

        SixteenProcessor saved;
        saved.setPanelSource (fixture());
        juce::MemoryBlock state;
        saved.getStateInformation (state);
        processor.setStateInformation (state.getData(), (int) state.getSize());   // the host, while the editor is open

        expect (formtest::fmWaitFor ([&] { return pads (editor) == 16; }), "the saved panel is shown: " + juce::String (pads (editor)));
        expectEquals (editor.statusStrip().statusText(), juce::String ("Restored"));
        expect (! editor.emptyPanel().isVisible(), "no empty state over it");
    }

    void hostRestoreOfNothingClears()
    {
        beginTest ("host restore of a state with no panel clears the panel");
        SixteenProcessor processor;
        processor.setPanelSource (fixture());
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        formtest::fmPump();
        expectEquals (pads (editor), 16);
        expect (! editor.emptyPanel().isVisible(), "a panel is shown");

        SixteenProcessor blank;
        juce::MemoryBlock state;
        blank.getStateInformation (state);
        processor.setStateInformation (state.getData(), (int) state.getSize());

        expect (formtest::fmWaitFor ([&] { return pads (editor) == 0; }), "the panel is gone: " + juce::String (pads (editor)));
        expect (editor.emptyPanel().isVisible(), "the empty state is back");
        expect (processor.panelSource().isEmpty(), "nothing saved");
        expect (! editor.statusStrip().isStreaming(), "not streaming");

        SixteenProcessor fresh;   // opening with nothing saved still shows the empty panel
        SixteenEditor again (fresh, testSeams (posts));
        expect (again.emptyPanel().isVisible() && pads (again) == 0, "empty at first");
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
        expectEquals (editor.statusStrip().statusText(), juce::String ("Type a request first, or use the suggestion."), "an empty request sends nothing and says why");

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

    /** Posts note 36 (pad 1) and runs the engine until pad 1's voice starts: the kit loads on a background thread. */
    static void hitPadOne (SixteenProcessor& processor)
    {
        const auto before = processor.getEngine().padHitCount (0);

        for (int attempt = 0; attempt < 100 && processor.getEngine().padHitCount (0) == before; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            processor.getEngine().postNote (36, 100);
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            buffer.clear();
            processor.processBlock (buffer, midi);
        }
    }

    void sequencerHitFlashesThePad()
    {
        beginTest ("a sequencer hit flashes the pad and a held key stays lit");
        SixteenProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        const juce::KeyPress z ('z', juce::ModifierKeys(), 'z');   // pad 1
        auto& activity = editor.padActivity();

        // No sleeping and no race with the 30 Hz timer: the timer is stopped and each tick is driven by the test.
        editor.stopTimerForTesting();
        editor.tickForTesting();   // baseline

        hitPadOne (processor);
        expect (! activity.isDown (1), "no tick yet, so nothing lit");
        editor.tickForTesting();
        expect (activity.isDown (1), "a count change lights the pad on the next tick");
        editor.tickForTesting();
        expect (! activity.isDown (1), "and the next quiet tick darkens it");
        expect (! activity.isDown (2), "no other pad lit");

        // A pad held by a key stays lit through a flash, and after it.
        expect (editor.keyPressed (z), "the key plays pad 1");
        hitPadOne (processor);
        editor.tickForTesting();
        editor.tickForTesting();
        expect (activity.isDown (1), "still held after the flash");
        editor.focusLost (juce::Component::focusChangedDirectly);
        expect (! activity.isDown (1), "dark once the key is released");

        // A key pressed while a flash is showing is not cleared when the flash ends.
        hitPadOne (processor);
        editor.tickForTesting();
        expect (activity.isDown (1), "flash lit");
        expect (editor.keyPressed (z), "key pressed during the flash");
        editor.tickForTesting();
        editor.tickForTesting();
        expect (activity.isDown (1), "the key's light outlives the flash");
        editor.focusLost (juce::Component::focusChangedDirectly);
        expect (! activity.isDown (1), "dark once released");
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
    void keyFieldSavesAndRemoves()
    {
        beginTest ("the Key call-out saves a key (Live at once) and removes it (Live gone at once); the key is never shown");
        const juce::String fakeKey { "test-key-0000abcd" };
        TempKeyFolder temp;
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, keySeams (posts, temp.folder));
        auto& strip = editor.statusStrip();

        expect (strip.apiKeyButton().getButtonText() == "Key" && strip.apiKeyButton().isVisible(), "a Key key in the strip");
        expect (strip.apiKeyButton().getRight() < strip.liveKey().getX(), "left of Live: " + strip.apiKeyButton().getBounds().toString());
        expect (! editor.requestController().liveAvailable(), "no key at open");

        strip.liveKey().triggerClick();
        formtest::fmPump();
        expectEquals (strip.statusText(), noKey);

        auto panel = editor.makeKeyPanel();
        expect (panel->field().getPasswordCharacter() != 0, "the field never shows the key");
        expectEquals (panel->stateText(), juce::String ("No key saved."));
        expect (panel->whereText().contains ("api-key"), "says where it is kept: " + panel->whereText());

        panel->field().setText (fakeKey, juce::dontSendNotification);
        panel->saveKey().triggerClick();
        formtest::fmPump();

        expect (editor.requestController().liveAvailable(), "Live available at once, no restart");
        expect (editor.requestController().mode() == RequestController::Mode::live && strip.liveKey().getToggleState(), "Live chosen");
        expect (strip.statusText() != noKey, "the no-key message is gone: " + strip.statusText());
        expect (sixteen::KeyStore (temp.folder).load() == fakeKey, "saved in the folder given");
        expectEquals (panel->stateText(), juce::String ("Key saved (ends in abcd)"));
        expect (panel->field().isEmpty(), "the field is cleared once saved");
        expect (! anyTextHolds (editor, fakeKey) && ! anyTextHolds (*panel, fakeKey), "no text anywhere holds the key");

        panel->removeKey().triggerClick();
        formtest::fmPump();

        expect (! editor.requestController().liveAvailable(), "Live unavailable at once");
        expect (editor.requestController().mode() == RequestController::Mode::replay && strip.replayKey().getToggleState(), "back to Replay");
        expect (! sixteen::KeyStore (temp.folder).file().exists(), "the file is gone");
        expectEquals (panel->stateText(), juce::String ("No key saved."));
    }

    void environmentKeyWins()
    {
        beginTest ("with SIXTEEN_API_KEY set, the call-out says so and Save and Remove leave Live on");
        const juce::String fakeKey { "test-key-0000abcd" };
        TempKeyFolder temp;
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, keySeams (posts, temp.folder, "test-env-key-2222wxyz"));
        expect (editor.requestController().mode() == RequestController::Mode::live, "Live at open, from the environment");

        auto panel = editor.makeKeyPanel();
        expect (panel->introText().contains ("SIXTEEN_API_KEY"), "says the key comes from the environment: " + panel->introText());

        panel->field().setText (fakeKey, juce::dontSendNotification);
        panel->saveKey().triggerClick();
        formtest::fmPump();
        expect (sixteen::KeyStore (temp.folder).load() == fakeKey, "Save still saves the key");
        expect (editor.requestController().liveAvailable(), "Live still available");

        panel->removeKey().triggerClick();
        formtest::fmPump();
        expect (editor.requestController().liveAvailable() && editor.requestController().mode() == RequestController::Mode::live,
                "Remove leaves the environment's key in use");
        expect (! anyTextHolds (editor, "test-env-key-2222wxyz") && ! anyTextHolds (*panel, "test-env-key-2222wxyz"), "no text holds the environment's key");
    }

    void keyPanelTextIsWhole()
    {
        beginTest ("the Key call-out shows every line whole, wrapping and growing to fit (I1)");
        TempKeyFolder temp;
        SixteenProcessor processor;
        Posts posts;

        for (const auto& env : { juce::String(), juce::String ("test-env-key-3333wxyz") })
        {
            SixteenEditor editor (processor, keySeams (posts, temp.folder, env));
            auto panel = editor.makeKeyPanel();
            const auto which = env.isEmpty() ? juce::String ("no environment key") : juce::String ("environment key");

            for (const auto* l : { &panel->introLabel(), &panel->stateLabel(), &panel->whereLabel() })
            {
                expect (labelShowsWhole (*l), which + ": whole in " + l->getBounds().toString() + ": " + l->getText());
                expect (panel->getLocalBounds().contains (l->getBounds()), which + ": inside the call-out: " + l->getBounds().toString());
            }

            expect (panel->getWidth() == sixteen::ui::KeyPanel::width, which + ": width unchanged");
        }
    }

    void secondWindowSeesTheKey()
    {
        beginTest ("a key saved in one window is Live in another at once; removed in one, gone from the other (I4)");
        const juce::String fakeKey { "test-key-0000abcd" };
        TempKeyFolder temp;
        SixteenProcessor processorA, processorB;   // the Standalone and a plugin, sharing one key file
        Posts postsA, postsB;
        SixteenEditor a (processorA, keySeams (postsA, temp.folder));
        SixteenEditor b (processorB, keySeams (postsB, temp.folder));
        expect (! b.requestController().liveAvailable(), "no key at open");

        auto panel = a.makeKeyPanel();
        panel->field().setText (fakeKey, juce::dontSendNotification);
        panel->saveKey().triggerClick();
        formtest::fmPump();

        b.statusStrip().liveKey().triggerClick();
        formtest::fmPump();
        expect (b.requestController().liveAvailable() && b.requestController().mode() == RequestController::Mode::live
                    && b.statusStrip().liveKey().getToggleState(), "the other window chose Live with the saved key");
        expect (b.statusStrip().statusText() != noKey, "no no-key message: " + b.statusStrip().statusText());

        panel->removeKey().triggerClick();
        formtest::fmPump();

        b.statusStrip().liveKey().triggerClick();
        formtest::fmPump();
        expect (! b.requestController().liveAvailable(), "the removed key is gone from the other window");
        expect (b.requestController().mode() == RequestController::Mode::replay && b.statusStrip().replayKey().getToggleState(), "back to Replay");
        expectEquals (b.statusStrip().statusText(), noKey);
    }

    void liveFailureKeepsTheEmptyState()
    {
        beginTest ("a first live request that fails before any text keeps the empty state");
        SixteenProcessor processor;
        Posts posts;
        auto seams = testSeams (posts);
        seams.liveConfig = []
        {
            transport::TransportConfig c;
            c.format = transport::Format::claude;
            c.endpoint = juce::URL ("http://127.0.0.1:9/v1/messages");   // nothing listens here
            c.model = "test-model";
            c.key = "test-key";
            return std::optional<transport::TransportConfig> (c);
        };
        SixteenEditor editor (processor, std::move (seams));
        expect (editor.requestController().mode() == RequestController::Mode::live, "Live at open");
        auto& field = editor.requestBar().field();
        field.setText ("Give me sixteen pads with a drum kit", juce::dontSendNotification);
        expect (field.keyPressed (juce::KeyPress (juce::KeyPress::returnKey)), "Enter is the field's");
        expect (formtest::fmWaitFor ([&] { return editor.statusStrip().statusText().startsWith ("Can't reach"); }, 20000), "the strip reports the failure: " + editor.statusStrip().statusText());
        expect (! editor.statusStrip().isStreaming(), "the failure ended the request");
        expect (editor.emptyPanel().isVisible(), "the empty state is still there");
    }

    void padsFollowTheMockup()
    {
        beginTest ("pads follow the mockup: 452 px grid, sound names drawn");
        SixteenProcessor processor;
        processor.setPanelSource (fixture());   // the 16 Pad(n) statements, no labels: every name comes from the kit
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        editor.panel().flushForTesting();

        const auto check = [&] (const juce::String& size)
        {
            std::vector<audio::Pad*> found;
            collectPads (editor.panel(), found);
            expectEquals ((int) found.size(), 16, size);
            juce::Rectangle<int> span;

            for (auto* pad : found)
            {
                const auto r = editor.getLocalArea (pad, pad->getLocalBounds());
                expect (r.getWidth() == r.getHeight() && r.getWidth() >= 111 && r.getWidth() <= 112,
                        size + ": pad " + juce::String (pad->number()) + " is " + r.toString());
                expect (editor.panel().getBounds().contains (r), size + ": pad " + juce::String (pad->number()) + " is in view: " + r.toString());
                span = span.isEmpty() ? r : span.getUnion (r);
            }

            // 2-pads.html: width 452 px, 2 px gaps, top-left of the panel (whole pixels: 4 x 111 + 3 x 2 = 450).
            expect (span.getWidth() >= 450 && span.getWidth() <= 452 && span.getHeight() == span.getWidth(), size + ": the grid spans " + span.toString());
            expect (span.getTopLeft() == editor.panel().getPosition(), size + ": top-left: " + span.toString());
        };

        check ("960 x 640");
        editor.setSize (1400, 900);
        editor.panel().flushForTesting();
        check ("1400 x 900");

        std::vector<audio::Pad*> found;
        collectPads (editor.panel(), found);
        audio::Pad* one = nullptr;

        for (auto* p : found)
            if (p->number() == 1)
                one = p;

        if (one == nullptr)
        {
            expect (false, "pad 1 is shown");
            return;
        }

        expectEquals (one->labelText(), juce::String ("Kick deep"), "pad 1's name from the kit manifest");

        // Drawn, not just stored: the label's band (.pl, bottom-left inside 9 x 10 px padding) differs from the pad fill.
        const auto image = one->createComponentSnapshot (one->getLocalBounds(), false, 1.0f);
        const auto band = juce::Rectangle<int> (10, one->getHeight() - 9 - 16, 80, 16);
        const auto fill = theme::themeOf (*one).key;
        expect (image.getPixelAt (one->getWidth() / 2, one->getHeight() / 2) == fill, "the snapshot is the pad's fill");
        expect (pixelsUnlike (image, band, fill) > 20, "the name is painted: " + juce::String (pixelsUnlike (image, band, fill)) + " pixels");
    }

    void buildKeyFitsItsText()
    {
        beginTest ("the Build key fits its text and icon");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        const auto text = juce::GlyphArrangement::getStringWidth (sixteen::ui::font (14.0f, 600), "Build");
        auto& key = editor.requestBar().buildKey();
        expect ((float) key.getWidth() >= text + 16.0f + 8.0f + 32.0f, "Build is " + juce::String (key.getWidth()) + " px for " + juce::String (text) + " px of text");

        // Drawn whole: the space the key leaves its text (after padding, gap and icon) holds the whole word, so JUCE
        // draws it without an ellipsis.
        expect (key.textArea().getWidth() >= text, "text area " + juce::String (key.textArea().getWidth()) + " px for " + juce::String (text) + " px");
    }

    /** S5: a synth's Keyboard plays its own MIDI channel through the editor's post, the laptop pad keys keep working beside it, and its
        Scope shows the processor's own copy of the output. */
    void synthKeyboardAndScope()
    {
        beginTest ("a synth Keyboard posts its channel and leaves the pad keys alone; the Scope shows the processor's output copy");
        SixteenProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        Posts posts;
        std::vector<std::array<int, 3>> onChannel;
        auto seams = testSeams (posts);
        seams.postOnChannel = [&onChannel] (int note, int velocity, int channel) { onChannel.push_back ({ note, velocity, channel }); };
        SixteenEditor editor (processor, seams);
        editor.panel().push ("root = Stack([bass])\n" + sixteenSynthProgram());
        editor.panel().end();
        editor.panel().flushForTesting();
        formtest::fmPump();
        auto* keys = dynamic_cast<audio::Keyboard*> (editor.panel().reconciler().find ("keys"));
        auto* scope = dynamic_cast<audio::Scope*> (editor.panel().reconciler().find ("scope"));
        expect (keys != nullptr && scope != nullptr, "the panel has its Keyboard and Scope");

        if (keys == nullptr || scope == nullptr)
            return;

        keys->midiState().noteOn (keys->keyboard().getMidiChannel(), 48, 0.5f);
        keys->midiState().noteOff (keys->keyboard().getMidiChannel(), 48, 0.0f);
        expect (onChannel == std::vector<std::array<int, 3>> { { 48, 64, 3 }, { 48, 0, 3 } }, "synth 2's keys go out on channel 3, press and release");
        expect (posts.empty(), "and never through the pad post");

        const juce::KeyPress z ('z', juce::ModifierKeys(), 'z');
        expect (editor.keyPressed (z), "pad key z still plays");
        expect (posts == Posts { { 36, 100 } }, "pad 1's note: the Keyboard took no pad key");

        // Output reaches the processor's scope copy only through its drain, and the Scope reads that copy.
        scope->refresh();
        float peak = 0.0f;

        for (const auto v : scope->drawn())
            peak = std::max (peak, std::abs (v));

        expectEquals (peak, 0.0f, "silent before any output");
        hitPadOne (processor);

        for (int block = 0; block < 8; ++block)
        {
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            buffer.clear();
            processor.processBlock (buffer, midi);
        }

        processor.drainAnalysisForTesting();
        scope->refresh();

        for (const auto v : scope->drawn())
            peak = std::max (peak, std::abs (v));

        expect (peak > 0.01f, "after a pad hit the Scope holds the output: peak " + juce::String (peak));
    }

    /** S3 / spec 5: `$pads_seconds_used` (0.1 s resolution) and `$pads_seconds_left` follow what the sample store holds, and a
        program cannot move them. */
    void secondsCountersFollowLoads()
    {
        beginTest ("a Device in the panel switches its slot on, and closing the window leaves it on");
        {
            SixteenProcessor processor;
            Posts posts;
            {
                SixteenEditor editor (processor, testSeams (posts));
                editor.panel().push ("root = Stack([fx])\nfx = Device(\"effect\", 2, [], \"Delay\")\n");
                editor.panel().end();
                editor.panel().flushForTesting();
                formtest::fmPump();
                expect (processor.getEngine().isActive (dspcore::fxId (1)), "effect 2 is on while the Device is shown");
                expectEquals ((int) *processor.parameters().getRawParameterValue ("fx2_type"), 2, "a delay");
            }

            expect (processor.getEngine().isActive (dspcore::fxId (1)), "the window closing is not a removal");
        }

        beginTest ("seconds counters follow loads");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, testSeams (posts));
        const auto read = [&] (const char* name) { return (double) editor.panel().runtime().store().get (name); };
        const auto tenth = [] (double v) { return std::round (v * 10.0) / 10.0; };

        // The kit loads on the loader thread; wait until the counter shows it.
        expect (formtest::fmWaitFor ([&] { return read ("$pads_seconds_used") > 8.0; }, 5000), "the kit's seconds are counted");
        const auto before = read ("$pads_seconds_used");
        expectWithinAbsoluteError (before, tenth (processor.sampleSecondsUsed()), 1.0e-9, "0.1 s resolution");
        expectWithinAbsoluteError (read ("$pads_seconds_left"), tenth (26.0 - processor.sampleSecondsUsed()), 1.0e-9, "left = 26 - used");

        // Pad 1 holds kick_deep (0.65 s); crash is 1.7 s.
        auto answered = std::make_shared<bool> (false);
        processor.toolSampleHost().load (1, "crash", [answered] (sixteen::SampleLoad r) { *answered = r.ok; });
        expect (formtest::fmWaitFor ([&] { return *answered; }, 5000), "crash loaded onto pad 1");
        expect (formtest::fmWaitFor ([&] { return read ("$pads_seconds_used") > before + 0.5; }, 3000), "the counter moved with the load");
        expectWithinAbsoluteError (read ("$pads_seconds_used") - before, 1.05, 0.11, "by crash minus kick_deep");
        expectWithinAbsoluteError (read ("$pads_seconds_used") + read ("$pads_seconds_left"), 26.0, 0.11, "used and left add up to 26");

        // Read-only: a program's write stands only until the next publish.
        editor.panel().runtime().setState ("$pads_seconds_left", 99.0);
        expect (formtest::fmWaitFor ([&] { return read ("$pads_seconds_left") < 26.0; }, 3000), "the host's value is back");
    }
};

static EditorTests editorTests;
