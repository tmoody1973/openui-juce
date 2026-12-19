#pragma once

#include <openui_juce/openui_juce.h>

namespace sixteen
{
    /** The model key a person saved through the Key call-out: one file, `folder/api-key`, holding the trimmed key and nothing
        else. On macOS and Linux the file is made owner read/write only (0600) before the key is written. The plugin and the
        Standalone share it. The key is a secret: nothing here logs it or puts it in an error. Message thread only. */
    class KeyStore final
    {
    public:
        /** `where` unset (juce::File()): no saved key; Save fails. */
        explicit KeyStore (juce::File where) : folder (std::move (where)) {}

        /** userApplicationDataDirectory/Sixteen (macOS: ~/Library/Sixteen), where the recordings folder also lives. */
        static juce::File defaultFolder();

        juce::File file() const  { return folder == juce::File() ? juce::File() : folder.getChildFile ("api-key"); }

        /** The saved key, trimmed; empty when there is no file or it holds only white space. */
        juce::String load() const;

        /** Writes the trimmed key; false (nothing written) when it is empty or the file cannot be written. */
        bool save (const juce::String& key) const;

        /** Deletes the file; true when no file is left. */
        bool remove() const;

        /** What the call-out shows for a saved key: "Key saved (ends in ab12)", "Key saved." for a key too short to show any
            of it, or "No key saved.". Never the key. */
        static juce::String describe (const juce::String& key);

    private:
        juce::File folder;
    };
}
