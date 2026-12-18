#include "../../apps/sixteen/PadKeys.h"
#include "../../apps/sixteen/SixteenEditor.h"
#include "../../apps/sixteen/SixteenProcessor.h"

#include <juce_events/juce_events.h>

#include <utility>
#include <vector>

// Task 2: the laptop keys play the sixteen pads. No window is ever opened: real keyboard focus and the wrapper type
// need one, so the editor's key handling is tested through its Seams.
namespace
{
    using Posts = std::vector<std::pair<int, int>>;

    sixteen::PadKeys::Post recorder (Posts& into)
    {
        return [&into] (int note, int velocity) { into.emplace_back (note, velocity); };
    }

    SixteenEditor::Seams seams (bool padKeys, bool textFocus, Posts& into)
    {
        SixteenEditor::Seams s;   // no recordings: no test here builds a request
        s.padKeysActive = padKeys;
        s.textFieldHasFocus = [textFocus] { return textFocus; };
        s.post = recorder (into);
        s.liveConfig = [] { return std::optional<openui::transport::TransportConfig>(); };   // never the shell's key
        return s;
    }
}

class SixteenKeysTests final : public juce::UnitTest
{
public:
    SixteenKeysTests() : juce::UnitTest ("Sixteen keys", "Sixteen") {}

    void runTest() override
    {
        testMapping();
        testPressAndRelease();
        testFocusLoss();
        testFocusLeavesFromAChild();
        testKeysReachTheEngine();
        testNotStandalone();
        testTextFieldFocus();
        testEditorDestroyedWithKeyHeld();
    }

private:
    void testMapping()
    {
        beginTest ("every pad key maps");
        const char keys[] = { '1', '2', '3', '4', 'q', 'w', 'e', 'r', 'a', 's', 'd', 'f', 'z', 'x', 'c', 'v' };
        const int pads[]  = { 13, 14, 15, 16, 9, 10, 11, 12, 5, 6, 7, 8, 1, 2, 3, 4 };

        for (int i = 0; i < 16; ++i)
        {
            expectEquals (sixteen::padForKey ((juce::juce_wchar) keys[i]), pads[i]);
            expectEquals (sixteen::padForKey (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) keys[i])), pads[i]);
        }

        for (char c : { '5', 't', ' ' })
            expectEquals (sixteen::padForKey ((juce::juce_wchar) c), 0);
    }

    void testPressAndRelease()
    {
        beginTest ("press and release");
        Posts posts;
        sixteen::PadKeys keys (recorder (posts));

        expect (keys.keyPressed (juce::KeyPress ('z')));
        expect (posts == Posts { { 36, 100 } });

        expect (keys.keyPressed (juce::KeyPress ('z')), "auto-repeat is consumed");
        expectEquals ((int) posts.size(), 1, "auto-repeat posts nothing");

        keys.releaseAll();
        expect (posts == Posts { { 36, 100 }, { 36, 0 } });
        keys.releaseAll();
        expectEquals ((int) posts.size(), 2, "released once");

        expect (! keys.keyPressed (juce::KeyPress ('t')), "not a pad key");
        expect (! keys.keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)), "Cmd+Z is not a pad");
        expectEquals ((int) posts.size(), 2);

        // keyStateChanged releases exactly the keys the "is down" query no longer reports.
        bool zDown = true;
        sixteen::PadKeys polled (recorder (posts), [&] (juce::juce_wchar c) { return c == 'z' && zDown; });
        posts.clear();
        polled.keyPressed (juce::KeyPress ('z'));
        polled.keyPressed (juce::KeyPress ('v'));
        polled.keyStateChanged();
        expect (posts == Posts { { 36, 100 }, { 39, 100 }, { 39, 0 } }, "v is up, z still down");
        zDown = false;
        polled.keyStateChanged();
        expect (posts == Posts { { 36, 100 }, { 39, 100 }, { 39, 0 }, { 36, 0 } });
    }

    void testFocusLoss()
    {
        beginTest ("focus loss releases held keys");
        Posts posts;
        sixteen::PadKeys keys (recorder (posts));
        keys.keyPressed (juce::KeyPress ('z'));
        keys.keyPressed (juce::KeyPress ('v'));
        posts.clear();
        keys.releaseAll();
        expect (posts == Posts { { 36, 0 }, { 39, 0 } });

        // And through the editor's own focusLost wiring.
        SixteenProcessor processor;
        Posts editorPosts;
        SixteenEditor editor (processor, seams (true, false, editorPosts));
        editor.keyPressed (juce::KeyPress ('z'));
        editor.keyPressed (juce::KeyPress ('v'));
        editorPosts.clear();
        editor.focusLost (juce::Component::focusChangedDirectly);
        expect (editorPosts == Posts { { 36, 0 }, { 39, 0 } }, "editor focusLost releases both keys and nothing else");
    }

    // Part 0 Task 2 minor. While a child (the request field) holds the focus, the editor's own focusLost never runs, so
    // focus leaving the window from there would leave a held pad on. JUCE calls focusOfChildComponentChanged when
    // hasKeyboardFocus (true) flips, that is when focus enters or leaves the editor's subtree
    // (Component::internalChildKeyboardFocusChange); it does not call it for a move from the editor to a child (the
    // editor's focusLost covers that, and key-ups bubble from a TextEditor to the editor's keyStateChanged). Real focus
    // needs a window on the desktop and no test shows one, so this calls the handler as JUCE would.
    void testFocusLeavesFromAChild()
    {
        beginTest ("focus leaving the editor from a focused child releases held keys");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, seams (true, false, posts));
        editor.keyPressed (juce::KeyPress ('z'));
        posts.clear();

        juce::Component& field = editor.requestBar().field();
        expect (editor.isParentOf (&field), "the request field is the editor's child");
        editor.focusOfChildComponentChanged (juce::Component::focusChangedDirectly);   // the subtree lost the focus
        expect (posts == Posts { { 36, 0 } }, "the held pad's note-off, and nothing else");
    }

    void testKeysReachTheEngine()
    {
        beginTest ("keys reach the engine");
        SixteenProcessor processor;
        processor.prepareToPlay (48000.0, 512);
        sixteen::PadKeys keys ([&processor] (int note, int velocity) { processor.getEngine().postNote (note, velocity); });

        // The factory kit loads on a background thread; retry until pad 5 has a sample and sounds.
        float peak = 0.0f;

        for (int attempt = 0; attempt < 50 && peak == 0.0f; ++attempt)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            keys.keyPressed (juce::KeyPress ('a'));   // pad 5, note 40

            for (int b = 0; b < 8; ++b)
            {
                juce::AudioBuffer<float> buffer (2, 512);
                juce::MidiBuffer midi;
                buffer.clear();
                processor.processBlock (buffer, midi);
                peak = juce::jmax (peak, buffer.getMagnitude (0, 512));
            }

            keys.releaseAll();
        }

        expect (peak > 0.0f, "pad 5 sounded after the 'a' key (peak " + juce::String (peak) + ")");
    }

    void testNotStandalone()
    {
        beginTest ("not standalone: no keys");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, seams (false, false, posts));
        expect (! editor.keyPressed (juce::KeyPress ('z')));
        expect (posts.empty());
    }

    void testTextFieldFocus()
    {
        beginTest ("text field has focus: no keys");
        SixteenProcessor processor;
        Posts posts;
        SixteenEditor editor (processor, seams (true, true, posts));
        expect (! editor.keyPressed (juce::KeyPress ('z')));
        expect (posts.empty());

        Posts clear;
        SixteenEditor free (processor, seams (true, false, clear));
        expect (free.keyPressed (juce::KeyPress ('z')), "no text field: the key is a pad");
        expect (clear == Posts { { 36, 100 } });
    }

    void testEditorDestroyedWithKeyHeld()
    {
        beginTest ("editor destroyed with a key held");
        SixteenProcessor processor;
        Posts posts;

        {
            SixteenEditor editor (processor, seams (true, false, posts));
            editor.keyPressed (juce::KeyPress ('z'));
            expectEquals ((int) posts.size(), 1);
        }

        expect (posts == Posts { { 36, 100 }, { 36, 0 } }, "note-off posted on destruction");
    }
};

static SixteenKeysTests sixteenKeysTests;
