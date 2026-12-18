#include "StoredMessage.h"

namespace openui::transport
{
    namespace
    {
        const juce::String markerPrefix ("]]>openui:");
        const juce::String contentMarker ("]]>openui:content");

        struct Marker { juce::String kind, attributes; };

        Marker readMarker (const juce::String& line)
        {
            const auto rest = line.substring (markerPrefix.length());
            const auto q = rest.indexOfChar ('?');
            return q < 0 ? Marker { rest.trim(), {} } : Marker { rest.substring (0, q).trim(), rest.substring (q + 1).trim() };
        }

        juce::String libraryFrom (const juce::String& attributes)
        {
            for (const auto& pair : juce::StringArray::fromTokens (attributes, "&", {}))
                if (pair.upToFirstOccurrenceOf ("=", false, false) == "library")
                    return juce::URL::removeEscapeChars (pair.fromFirstOccurrenceOf ("=", false, false));

            return {};
        }

        /** Where a `content` marker begins in the middle of a line (followed by `?`, a line end or the end), or -1. */
        int midLineContentMarker (const juce::String& line)
        {
            for (int from = 1; (from = line.indexOf (from, contentMarker)) >= 0; ++from)
            {
                const auto after = from + contentMarker.length();

                if (after >= line.length() || line[after] == '?')
                    return from;
            }

            return -1;
        }

        struct Reader
        {
            juce::String preamble;                  // text before the first marker
            juce::StringArray lines;                // body of the section being read
            juce::String kind { "pre" };
            juce::String content, context, library; // the last content attempt
            bool sawContent = false, ended = false;

            void closeSection()
            {
                const auto body = lines.joinIntoString ("\n");
                lines.clear();

                if (kind == "pre")      preamble = body;
                else if (kind == "content") content = body;
                else if (kind == "context") context = body;
            }

            void open (const Marker& m)
            {
                if (m.kind == "end")        // one line, no body: the section it interrupts carries on
                {
                    ended = true;
                    return;
                }

                closeSection();
                kind = m.kind;

                if (m.kind == "content")    // a new attempt: what came before it belongs to the failed one
                {
                    sawContent = true;
                    content = {};
                    context = {};
                    library = libraryFrom (m.attributes);
                    ended = false;
                }
            }

            void line (const juce::String& text)
            {
                if (text.startsWith (markerPrefix))
                {
                    open (readMarker (text));
                    return;
                }

                if (const auto at = midLineContentMarker (text); at >= 0)
                {
                    lines.add (text.substring (0, at));
                    open (readMarker (text.substring (at)));
                    return;
                }

                lines.add (text);
            }
        };
    }

    StoredMessage parseStoredMessage (const juce::String& text)
    {
        Reader reader;

        auto lines = juce::StringArray::fromLines (text);

        if (lines.size() > 1 && lines[lines.size() - 1].isEmpty())   // the message's own final line break is not a blank line
            lines.remove (lines.size() - 1);

        for (const auto& l : lines)
            reader.line (l);

        reader.closeSection();

        StoredMessage out;
        out.content = reader.sawContent ? reader.content : reader.preamble;
        out.library = reader.library;
        out.ended = reader.ended;

        if (reader.context.trim().isNotEmpty())
            juce::JSON::parse (reader.context, out.context);   // a bad context leaves it void: the host owns its shape

        return out;
    }

    juce::String writeStoredMessage (const juce::String& content, const juce::var& context, const juce::String& libraryAtVersion)
    {
        juce::String out ("]]>openui:content");

        if (libraryAtVersion.isNotEmpty())
            out << "?library=" << juce::URL::addEscapeChars (libraryAtVersion, true);

        out << "\n" << content << "\n";

        if (! context.isVoid())
            out << "]]>openui:context\n" << juce::JSON::toString (context, true) << "\n";

        return out + "]]>openui:end\n";
    }
}
