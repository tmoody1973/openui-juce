#pragma once

namespace openui::embedded
{
    /** The standard component library: `openuiLibrary.toSpec()` as UTF-8 JSON (vendor/openui-react-ui-0.20.3).
        It holds non-ASCII text: read it with `juce::String::fromUTF8 (standardLibraryJson, standardLibraryJsonSize)`. */
    extern const char* const standardLibraryJson;
    extern const int standardLibraryJsonSize;

    /** A stored zip of every Lucide SVG (vendor/lucide-0.562.0), by kebab-case file name. */
    extern const unsigned char lucideZip[];
    extern const int lucideZipSize;
}
