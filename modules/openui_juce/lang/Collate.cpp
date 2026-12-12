#include "Collate.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace openui::lang
{
    namespace
    {
        // ponytail: a fold table for Latin-1 Supplement and Latin Extended-A only, not full Unicode
        // collation (that needs ICU or the CLDR tables). Other scripts compare by code point; add
        // ranges here, or link ICU, when a library needs them.
        //
        // One character per code point. Bases keep their case; '*' is an expansion (expansionOf),
        // '#' is not a letter. Accent marks: ' acute, ` grave, u breve, ^ circumflex, v caron,
        // o ring, : diaeresis, " double acute, ~ tilde, . dot above, c cedilla, , ogonek,
        // = macron, / stroke or a letter of its own, - none.
        constexpr char latin1Bases[]  = "AAAAAA*CEEEEIIIIDNOOOOO#OUUUUY#*aaaaaa*ceeeeiiiidnooooo#ouuuuy#y";   // U+00C0..
        constexpr char latin1Marks[]  = "`'^~:o-c`'^:`'^:/~`'^~:-/`'^:'--`'^~:o-c`'^:`'^:/~`'^~:-/`'^:'-:";
        constexpr char latinExtBases[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIi**JjKkkLlLlLlLlLlNnNnNnnNn"
                                         "OoOoOo**RrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";               // U+0100..
        constexpr char latinExtMarks[] = "==uu,,''^^..vvvv//==uu..,,vv^^uu..cc^^//~~==uu,,./--^^cc/''ccvv..//''ccvv///"
                                         "==uu\"\"--''ccvv''^^ccvvccvv//~~==uuoo\"\",,^^^^:''..vv/";
        constexpr char accentOrder[] = "-'`u^vo:\"~.c,=/*";   // secondary weights, after DUCET; '*' marks an expansion

        static_assert (sizeof (latin1Bases) == 65 && sizeof (latin1Marks) == 65);
        static_assert (sizeof (latinExtBases) == 129 && sizeof (latinExtMarks) == 129);

        struct CollationUnit
        {
            char32_t base;   // case folded
            int accent;      // index in accentOrder
            int upper;       // 1 for uppercase: lowercase sorts first
        };

        const char* expansionOf (char32_t c)
        {
            if (c == 0xC6)   return "AE";
            if (c == 0xE6)   return "ae";
            if (c == 0xDF)   return "ss";
            if (c == 0x132)  return "IJ";
            if (c == 0x133)  return "ij";
            if (c == 0x152)  return "OE";
            if (c == 0x153)  return "oe";
            return "";
        }

        void addLetter (std::vector<CollationUnit>& units, char letter, char mark)
        {
            const bool upper = letter >= 'A' && letter <= 'Z';
            const auto base = (char32_t) (upper ? letter - 'A' + 'a' : letter);
            const auto accent = std::string_view (accentOrder).find (mark);
            units.push_back ({ base, accent == std::string_view::npos ? 0 : (int) accent, upper ? 1 : 0 });
        }

        void addCharacter (std::vector<CollationUnit>& units, char32_t c)
        {
            char letter = 0, mark = '-';

            if (c >= 'A' && c <= 'Z')
                letter = (char) c;
            else if (c >= 0xC0 && c <= 0xFF)
                letter = latin1Bases[c - 0xC0], mark = latin1Marks[c - 0xC0];
            else if (c >= 0x100 && c <= 0x17F)
                letter = latinExtBases[c - 0x100], mark = latinExtMarks[c - 0x100];

            if (letter == '*')
            {
                for (const auto* e = expansionOf (c); *e != 0; ++e)
                    addLetter (units, *e, '*');
            }
            else if (letter != 0 && letter != '#')
            {
                addLetter (units, letter, mark);
            }
            else
            {
                units.push_back ({ c, 0, 0 });
            }
        }

        std::vector<CollationUnit> collationUnits (const juce::String& s)
        {
            std::vector<CollationUnit> units;

            for (auto p = s.getCharPointer(); ! p.isEmpty();)
                addCharacter (units, (char32_t) p.getAndAdvance());

            return units;
        }

        /** One level: units compared in order, then the shorter string first. */
        template <typename Key>
        int compareLevel (const std::vector<CollationUnit>& a, const std::vector<CollationUnit>& b, Key key)
        {
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
                if (const auto x = key (a[i]), y = key (b[i]); x != y)
                    return x < y ? -1 : 1;

            return a.size() == b.size() ? 0 : (a.size() < b.size() ? -1 : 1);
        }
    }

    int localeCompare (const juce::String& a, const juce::String& b)
    {
        const auto x = collationUnits (a), y = collationUnits (b);

        if (const auto base = compareLevel (x, y, [] (const CollationUnit& u) { return (int64_t) u.base; }); base != 0)
            return base;

        if (const auto accent = compareLevel (x, y, [] (const CollationUnit& u) { return (int64_t) u.accent; }); accent != 0)
            return accent;

        return compareLevel (x, y, [] (const CollationUnit& u) { return (int64_t) u.upper; });
    }
}
