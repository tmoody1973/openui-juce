#pragma once

#include <juce_core/juce_core.h>
#include <openui_juce/openui_juce.h>

// Hand-written stream fixtures (each starts with a `: synthetic` comment) and the program they all carry.
namespace streamfixtures
{
    inline const juce::String program = juce::String (juce::CharPointer_UTF8 ("root = Stack([t])\nt = Text(\"Sixteen \xe2\x80\x94 ready\")"));

    inline std::string load (const char* name)
    {
        return juce::File (OPENUI_STREAM_FIXTURES_DIR).getChildFile (name).loadFileAsString().toStdString();
    }

    inline std::vector<openui::transport::SseEvent> events (const char* name)
    {
        const auto bytes = load (name);
        openui::transport::SseParser p;
        return p.push (bytes.data(), bytes.size());
    }
}
