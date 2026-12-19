#pragma once

#include <juce_core/juce_core.h>
#include <iostream>

// A UnitTestRunner that prints to stdout on every platform. JUCE's default sends test output to
// Logger::outputDebugString, which on Windows goes to the debugger, so CI logs showed no failure lines there.
struct ConsoleRunner : juce::UnitTestRunner
{
    void logMessage (const juce::String& message) override  { std::cout << message << std::endl; }
};
