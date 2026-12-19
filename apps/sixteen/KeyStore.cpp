#include "KeyStore.h"

#if JUCE_MAC || JUCE_LINUX
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace sixteen
{
    namespace
    {
        constexpr int shownEnding = 4, shortestToShow = 12;   // a key shorter than 12 shows none of itself

       #if JUCE_MAC || JUCE_LINUX
        // Opened 0600 and narrowed to 0600 again (an existing file keeps its old mode through O_CREAT) before any byte is
        // written: there is no moment where the key sits in a file others can read.
        bool writeOwnerOnly (const juce::File& f, const juce::String& text)
        {
            const int fd = ::open (f.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, S_IRUSR | S_IWUSR);

            if (fd < 0)
                return false;

            const auto* bytes = text.toRawUTF8();
            const auto size = (ssize_t) text.getNumBytesAsUTF8();
            const bool ok = ::fchmod (fd, S_IRUSR | S_IWUSR) == 0 && ::write (fd, bytes, (size_t) size) == size;
            return (::close (fd) == 0) && ok;
        }
       #else
        // ponytail: Windows keeps the user profile's own permissions (AppData is per-user); an ACL call if that is not enough.
        bool writeOwnerOnly (const juce::File& f, const juce::String& text)  { return f.replaceWithText (text, false, false, nullptr); }
       #endif
    }

    juce::File KeyStore::defaultFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Sixteen");
    }

    juce::String KeyStore::load() const
    {
        const auto f = file();
        return f.existsAsFile() ? f.loadFileAsString().trim() : juce::String();
    }

    bool KeyStore::save (const juce::String& key) const
    {
        const auto trimmed = key.trim();
        const auto f = file();
        return trimmed.isNotEmpty() && f != juce::File() && folder.createDirectory().wasOk() && writeOwnerOnly (f, trimmed);
    }

    bool KeyStore::remove() const
    {
        const auto f = file();
        return f == juce::File() || ! f.exists() || f.deleteFile();
    }

    juce::String KeyStore::describe (const juce::String& key)
    {
        if (key.isEmpty())
            return "No key saved.";

        return key.length() < shortestToShow ? juce::String ("Key saved.")
                                             : "Key saved (ends in " + key.getLastCharacters (shownEnding) + ")";
    }
}
