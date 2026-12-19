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
        // Written whole to `api-key.tmp` and renamed over `api-key`, so a failed or short write (disk full) never leaves an
        // empty or partial key and the old one stays (review M1). The temp file is created 0600 and narrowed to 0600 again
        // before any byte is written: there is no moment where the key sits in a file others can read. O_EXCL|O_NOFOLLOW
        // refuse anything already at that name, a planted link included; a crash's leftover is unlinked first.
        bool writeOwnerOnly (const juce::File& f, const juce::String& text)
        {
            const auto tempPath = f.getSiblingFile (f.getFileName() + ".tmp").getFullPathName();
            ::unlink (tempPath.toRawUTF8());

            const int fd = ::open (tempPath.toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, S_IRUSR | S_IWUSR);

            if (fd < 0)
                return false;

            const auto* bytes = text.toRawUTF8();
            const auto size = (ssize_t) text.getNumBytesAsUTF8();
            const bool written = ::fchmod (fd, S_IRUSR | S_IWUSR) == 0 && ::write (fd, bytes, (size_t) size) == size && ::fsync (fd) == 0;
            const bool closed = ::close (fd) == 0;

            if (written && closed && ::rename (tempPath.toRawUTF8(), f.getFullPathName().toRawUTF8()) == 0)
                return true;

            ::unlink (tempPath.toRawUTF8());
            return false;
        }
       #else
        // ponytail: Windows keeps the user profile's own permissions (AppData is per-user); an ACL call if that is not enough.
        // replaceWithText already writes a temporary file and moves it over the target, so a failed write keeps the old key.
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
