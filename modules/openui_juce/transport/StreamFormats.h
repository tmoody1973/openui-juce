#pragma once

#include "SseParser.h"

namespace openui::transport
{
    enum class Format { claude, openAi };

    /** What one server-sent event means to the program being streamed. `text` is the new program text (kind text) or the
        service's own message (kind error). */
    struct StreamDelta
    {
        enum class Kind { text, end, error, ignore } kind = Kind::ignore;
        juce::String text;
    };

    /** Anthropic Messages stream: `content_block_delta` + `text_delta` is text, `message_stop` ends, `error` fails, the rest is ignored. */
    StreamDelta readClaudeEvent (const SseEvent&);

    /** OpenAI-style chat completions stream: `choices[0].delta.content` is text, `[DONE]` ends, an `error` object fails. */
    StreamDelta readOpenAiEvent (const SseEvent&);
}
