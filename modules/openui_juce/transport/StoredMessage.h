#pragma once

#include <juce_core/juce_core.h>

namespace openui::transport
{
    /** A stored model reply (spec/prompt.md section 7): the program, the host's context JSON, the library it was written for, and
        whether the stream reached its end line. `ended == false` means the stream died; the content is still usable. */
    struct StoredMessage
    {
        juce::String content;
        juce::var context;
        juce::String library;
        bool ended = false;
    };

    /** Reads a stored message. Markers count only at line start (a `content` marker mid-line also starts a line); the last
        `content` wins and drops any context or end that came before it; text before the first marker is the content when there
        is no `content` marker; unknown kinds are skipped. */
    StoredMessage parseStoredMessage (const juce::String& text);

    /** Writes `content`, then `context` (omitted when void), then `end`. `libraryAtVersion` is "id@version"; `@` is written as %40. */
    juce::String writeStoredMessage (const juce::String& content, const juce::var& context, const juce::String& libraryAtVersion);
}
