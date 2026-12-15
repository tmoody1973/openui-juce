#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>

namespace sixteen
{
    /** The laptop keys that play the sixteen pads, a QWERTY grid whose bottom row is pads 1 to 4:
            1 2 3 4  = pads 13-16     q w e r = pads 9-12     a s d f = pads 5-8     z x c v = pads 1-4.
        Case-insensitive. Returns 1 to 16, or 0 when the character is not a pad key. */
    int padForKey (juce::juce_wchar character) noexcept;

    /** Pad n is MIDI note 35 + n (note 36 is pad 1). */
    constexpr int noteForPad (int pad) noexcept { return 35 + pad; }

    /** Message thread only. Turns key presses into note-on and note-off posts, one note per held key: a second
        keyPressed for a key already held (auto-repeat) posts nothing. */
    class PadKeys
    {
    public:
        using Post = std::function<void (int note, int velocity)>;
        using IsDown = std::function<bool (juce::juce_wchar character)>;

        /** `isDown` answers whether a pad key is still held; the default asks JUCE (KeyPress::isKeyCurrentlyDown),
            which needs a real window, so tests pass their own. */
        explicit PadKeys (Post post, IsDown isDown = {});

        /** True when the key is a pad key and was consumed. Keys with Cmd, Ctrl or Alt are not pad keys. */
        bool keyPressed (const juce::KeyPress&);

        /** Posts the note-off of every held key that is no longer down. Call from Component::keyStateChanged. */
        void keyStateChanged();

        /** Posts the note-off of every held key. Call when focus is lost or the editor goes away. */
        void releaseAll();

    private:
        void release (int pad);

        Post post;
        IsDown isDown;
        std::array<bool, 17> held {};   // index 1 to 16
    };
}
