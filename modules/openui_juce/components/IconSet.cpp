#include "IconSet.h"

#include "embedded/Embedded.h"

#include <map>

// The bundled icon set (design 6.11): Lucide 0.562.0, ISC licence (vendor/lucide-0.562.0), a stored zip
// of 1912 `<kebab-name>.svg` files compiled in as `embedded::lucideZip`.
//
// Cost: the zip is opened once, on the first lookup (message thread only, as the header says),
// which reads its central directory (1912 entries) and nothing else. A lookup then reads and parses that one
// SVG and keeps the result; later lookups of the same name copy the parsed Drawable. A component asks only
// when its icon name changes, never on every update.
//
// JUCE 9's SVG reader has no `currentColor` (juce_SVGParser.cpp has no such colour), and every Lucide icon
// strokes with it. The text is changed to a fixed stand-in colour before parsing; `tint` swaps that for the
// colour the caller wants (Drawable::replaceColour reaches fill and stroke).
//
// JUCE API used, confirmed in .cache/deps/juce-src (JUCE 9.0.7): ZipFile (unique_ptr<InputStream>),
// ZipFile::getIndexOfFileName / createStreamForEntry, Drawable::createFromSVGString, Drawable::replaceColour.

namespace openui::render
{
    namespace
    {
        constexpr juce::uint32 iconStandInArgb = 0xff010203;   // literal-ok: a marker the icon is tinted away from, never painted

        // Deleted at shutdown (the parsed Drawables must be gone before JUCE's leak check); a lookup after
        // that, which a host should not make, opens the zip again.
        struct IconZip final : juce::DeletedAtShutdown
        {
            IconZip()
                : zip (std::make_unique<juce::MemoryInputStream> (embedded::lucideZip, (size_t) embedded::lucideZipSize, false))
            {
                ++opens;
            }

            ~IconZip() override  { instance = nullptr; }

            juce::ZipFile zip;
            std::map<juce::String, std::unique_ptr<juce::Drawable>> parsed;   // by name; only names that exist
            static inline int opens = 0;
            static inline IconZip* instance = nullptr;
        };

        IconZip& iconZip()
        {
            if (IconZip::instance == nullptr)
                IconZip::instance = new IconZip();

            return *IconZip::instance;
        }

        /** The text of `<name>.svg`, or an empty string for a name that is not an entry. */
        juce::String iconSvgText (IconZip& z, const juce::String& name)
        {
            const auto index = z.zip.getIndexOfFileName (name + ".svg");

            if (index < 0)
                return {};

            const std::unique_ptr<juce::InputStream> stream (z.zip.createStreamForEntry (index));
            return stream != nullptr ? stream->readEntireStreamAsString() : juce::String();
        }
    }

    std::unique_ptr<juce::Drawable> IconSet::find (const juce::String& kebabName)
    {
        JUCE_ASSERT_MESSAGE_THREAD

        // A name is a file name in the zip's root: nothing with a path or an extension in it is an icon.
        if (kebabName.isEmpty() || kebabName.containsAnyOf ("/\\.:"))
            return nullptr;

        auto& z = iconZip();

        if (const auto it = z.parsed.find (kebabName); it != z.parsed.end())
            return it->second->createCopy();

        auto svg = iconSvgText (z, kebabName);

        if (svg.isEmpty())
            return nullptr;

        const auto standIn = currentColourStandIn().toDisplayString (false);
        svg = svg.replace ("currentColor", "#" + standIn);

        auto drawable = juce::Drawable::createFromSVGString (svg);

        if (drawable == nullptr)
            return nullptr;

        auto copy = drawable->createCopy();
        z.parsed[kebabName] = std::move (drawable);
        return copy;
    }

    juce::Colour IconSet::currentColourStandIn()  { return juce::Colour (iconStandInArgb); }   // literal-ok: the marker above, never painted

    void IconSet::tint (juce::Drawable& drawable, juce::Colour colour)
    {
        drawable.replaceColour (currentColourStandIn(), colour);
    }

    int IconSet::zipOpenCount()  { return IconZip::opens; }
}
