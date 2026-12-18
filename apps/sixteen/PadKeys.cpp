#include "PadKeys.h"

namespace sixteen
{
    namespace
    {
        // Index = pad - 1. Reads bottom row left to right (pads 1-4), then up the keyboard.
        constexpr char padKeyChars[] = "zxcvasdfqwer1234";

        int normalise (juce::juce_wchar c) noexcept { return (int) juce::CharacterFunctions::toLowerCase (c); }
    }

    int padForKey (juce::juce_wchar character) noexcept
    {
        const auto c = normalise (character);

        for (int i = 0; i < 16; ++i)
            if (padKeyChars[i] == c)
                return i + 1;

        return 0;
    }

    PadKeys::PadKeys (Post p, IsDown down) : post (std::move (p)), isDown (std::move (down))
    {
        if (! isDown)
            isDown = [] (juce::juce_wchar c)
            {
                // JUCE key codes for letters and digits are the upper-case character.
                return juce::KeyPress::isKeyCurrentlyDown ((int) juce::CharacterFunctions::toUpperCase (c));
            };
    }

    bool PadKeys::keyPressed (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
            return false;

        const auto character = key.getTextCharacter() != 0 ? key.getTextCharacter() : (juce::juce_wchar) key.getKeyCode();
        const auto pad = padForKey (character);

        if (pad == 0)
            return false;

        if (! held[(size_t) pad])
        {
            held[(size_t) pad] = true;
            post (noteForPad (pad), 100);
        }

        return true;
    }

    void PadKeys::keyStateChanged()
    {
        for (int pad = 1; pad <= 16; ++pad)
            if (held[(size_t) pad] && ! isDown ((juce::juce_wchar) padKeyChars[pad - 1]))
                release (pad);
    }

    void PadKeys::releaseAll()
    {
        for (int pad = 1; pad <= 16; ++pad)
            if (held[(size_t) pad])
                release (pad);
    }

    void PadKeys::release (int pad)
    {
        held[(size_t) pad] = false;
        post (noteForPad (pad), 0);
    }
}
