#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace openui::render
{
    /** The bundled icon set (design 6.11): every Lucide SVG (vendor/lucide-0.562.0, ISC), read from the
        zip compiled into the module (`embedded::lucideZip`). Message thread only. */
    class IconSet
    {
    public:
        /** A new Drawable for the icon `kebabName` (`"circle-check"`), or null for a name the set does
            not have. The zip is opened once, on the first call; each icon is parsed once and later calls
            copy it. Strokes carry `currentColourStandIn()`: call `tint` to set the colour you want. */
        static std::unique_ptr<juce::Drawable> find (const juce::String& kebabName);

        /** The SVGs say `currentColor`; JUCE's SVG reader has no such colour, so it is written as this
            one before parsing. */
        static juce::Colour currentColourStandIn();

        /** Gives the icon `colour` in place of `currentColor`. */
        static void tint (juce::Drawable&, juce::Colour);

        /** How many times the zip has been opened (1 after the first `find`, whatever follows). */
        static int zipOpenCount();
    };
}
