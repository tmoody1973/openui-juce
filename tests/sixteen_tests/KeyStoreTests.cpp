#include "../../apps/sixteen/KeyStore.h"

#if JUCE_MAC || JUCE_LINUX
 #include <sys/stat.h>
#endif

// The saved model key (key-field brief, Dec 19). Every store here lives in a fresh temp folder: no test reads the real key file
// or the real environment's key. The keys are obvious fakes, and no test message ever carries one.
namespace
{
    const juce::String fakeKey { "test-key-0000abcd" };
    const juce::String envKey { "test-env-key-1111wxyz" };

    struct TempFolder
    {
        TempFolder() : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("sixteen-keys", {}, false)) {}
        ~TempFolder()  { folder.deleteRecursively(); }
        juce::File folder;
    };

    openui::transport::Environment environmentWith (juce::String key)
    {
        return [key] (const juce::String& name) { return name == "SIXTEEN_API_KEY" ? key : juce::String(); };
    }

   #if JUCE_MAC || JUCE_LINUX
    int modeOf (const juce::File& f)
    {
        struct stat s {};
        return stat (f.getFullPathName().toRawUTF8(), &s) == 0 ? (int) (s.st_mode & 0777) : -1;
    }
   #endif
}

class KeyStoreTests final : public juce::UnitTest
{
public:
    KeyStoreTests() : juce::UnitTest ("Sixteen key store", "sixteen") {}

    void runTest() override
    {
        beginTest ("a saved key comes back trimmed; Remove deletes the file");
        {
            TempFolder temp;
            sixteen::KeyStore store (temp.folder);
            expect (store.load().isEmpty(), "no file: no key");

            expect (store.save ("  " + fakeKey + "\n"), "saved");
            expect (store.file().existsAsFile(), "the file exists");
            expect (store.file().getParentDirectory() == temp.folder && store.file().getFileName() == "api-key", "folder/api-key");
            expect (store.load() == fakeKey, "loads the trimmed key");
            expect (store.file().loadFileAsString() == fakeKey, "the file holds the trimmed key and nothing else");
            expect (sixteen::KeyStore (temp.folder).load() == fakeKey, "a second store over the same folder sees it");

            expect (store.remove(), "removed");
            expect (! store.file().exists(), "Remove deletes the file");
            expect (store.load().isEmpty(), "no key after Remove");
        }

        beginTest ("an empty file or an empty key is no key");
        {
            TempFolder temp;
            sixteen::KeyStore store (temp.folder);
            expect (temp.folder.createDirectory().wasOk() && store.file().replaceWithText (" \n"), "an empty file written");
            expect (store.load().isEmpty(), "an empty file is no key");
            expect (! store.save ("   "), "an empty key is not saved");
        }

       #if JUCE_MAC || JUCE_LINUX
        beginTest ("the saved file is readable only by its owner (0600)");
        {
            TempFolder temp;
            sixteen::KeyStore store (temp.folder);
            expect (store.save (fakeKey), "saved");
            expectEquals (modeOf (store.file()), 0600);

            // A file left world-readable by something else is narrowed before the key is written into it.
            expect (store.file().replaceWithText ("old") && chmod (store.file().getFullPathName().toRawUTF8(), 0644) == 0, "made 0644");
            expect (store.save (fakeKey), "saved again");
            expectEquals (modeOf (store.file()), 0600);
        }

        beginTest ("a save replaces the file whole: a failed write keeps the old key, nothing half-written is left");
        {
            TempFolder temp;
            sixteen::KeyStore store (temp.folder);
            const juce::String newKey { "test-key-9999efgh" };
            expect (store.save (fakeKey), "saved");

            // A leftover temporary file from an earlier crash does not block the next save.
            expect (temp.folder.getChildFile ("api-key.tmp").replaceWithText ("partial"), "leftover temp written");
            expect (store.save (newKey), "saved over a leftover temp file");
            expect (store.load() == newKey, "the new key");
            expect (temp.folder.findChildFiles (juce::File::findFilesAndDirectories, false).size() == 1, "only api-key is left");
            expectEquals (modeOf (store.file()), 0600);

            // A folder nothing new can be written into: the save fails and the old key is still there, whole.
            expect (chmod (temp.folder.getFullPathName().toRawUTF8(), 0500) == 0, "folder made read-only");
            expect (! store.save (fakeKey), "the save fails");
            expect (chmod (temp.folder.getFullPathName().toRawUTF8(), 0700) == 0, "folder writable again");
            expect (store.load() == newKey, "the old key is intact");
            expect (temp.folder.findChildFiles (juce::File::findFilesAndDirectories, false).size() == 1, "no partial file left");
        }
       #endif

        beginTest ("the environment's key wins over the saved key");
        {
            const auto none = environmentWith ({});
            juce::String why;

            expect (! openui::transport::configFrom ({}, none, why).has_value(), "no key anywhere: no config");
            expectEquals (why, juce::String ("No key set. Click Key to add one."));

            const auto saved = openui::transport::configFrom (fakeKey, none, why);
            expect (saved.has_value() && saved->key == fakeKey, "the saved key, with no environment key");
            expect (saved.has_value() && saved->format == openui::transport::Format::claude && saved->model == "claude-sonnet-5-5",
                    "the environment's defaults still apply");

            const auto env = openui::transport::configFrom (fakeKey, environmentWith (envKey), why);
            expect (env.has_value() && env->key == envKey, "the environment's key wins");

            const auto envOnly = openui::transport::configFrom ({}, environmentWith (envKey), why);
            expect (envOnly.has_value() && envOnly->key == envKey, "the environment's key alone");
        }

        beginTest ("the key's ending, never the key");
        {
            expectEquals (sixteen::KeyStore::describe (fakeKey), juce::String ("Key saved (ends in abcd)"));
            expectEquals (sixteen::KeyStore::describe ({}), juce::String ("No key saved."));
            expectEquals (sixteen::KeyStore::describe ("short"), juce::String ("Key saved."));   // too short to show any of it
        }
    }
};

static KeyStoreTests keyStoreTests;
