# Fails, naming file:line, if a component or the render layer writes a colour as a literal instead of reading a theme token.
# Scans modules/openui_juce/components/, modules/openui_juce/render/ and apps/gallery/ recursively (theme/ is where the
# literals live). The gallery has the same rules and no exceptions of its own.
# Run as: cmake -P cmake/CheckNoColourLiterals.cmake   (from any directory)
#
# A literal is, outside comments and string literals: a hex colour with six or more digits (0xffb71c1c or 0XFFB71C1C), a named
# juce::Colours:: colour other than the two transparent ones, juce::Colour built from digits, a cast or a bare constant
# (juce::Colour (argb)), Colour::greyLevel, or Colour::fromRGB / fromHSV / fromHSL / fromFloatRGBA / fromString.
# A line that needs one for a technical reason (not a theme colour) says why in a comment containing `literal-ok`.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE files
    "${root}/modules/openui_juce/components/*.cpp" "${root}/modules/openui_juce/components/*.h"
    "${root}/modules/openui_juce/render/*.cpp"     "${root}/modules/openui_juce/render/*.h"
    "${root}/apps/gallery/*.cpp"                   "${root}/apps/gallery/*.h")

set(hex6 "0[xX][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]")
set(offenders "")
set(scanned 0)

foreach(f IN LISTS files)
    file(READ "${f}" content)
    # Keep every line: protect the characters CMake treats as list syntax, then split on newlines (a marker keeps empty lines).
    string(REPLACE ";" "<semi>" content "${content}")
    string(REPLACE "[" "<lb>" content "${content}")
    string(REPLACE "]" "<rb>" content "${content}")
    string(REPLACE "\n" "<nl>;" content "${content}")
    set(in_block FALSE)
    set(line_no 0)
    math(EXPR scanned "${scanned} + 1")

    foreach(raw IN LISTS content)
        math(EXPR line_no "${line_no} + 1")
        string(REPLACE "<nl>" "" line "${raw}")
        set(original "${line}")   # what the report shows: the line as written, before strings and comments are blanked

        if(line MATCHES "literal-ok")
            continue()
        endif()

        if(in_block)
            if(line MATCHES "\\*/")
                string(REGEX REPLACE "^.*\\*/" "" line "${line}")
                set(in_block FALSE)
            else()
                continue()
            endif()
        endif()

        # String and character literals go first, so a `//` or `/*` inside one does not hide the code after it.
        string(REGEX REPLACE "'([^'\\\\]|\\\\.)'" "''" line "${line}")
        string(REGEX REPLACE "\"([^\"\\\\]|\\\\.)*\"" "\"\"" line "${line}")
        string(REGEX REPLACE "/\\*([^*]|\\*[^/])*\\*/" "" line "${line}")   # a comment closed on the same line
        if(line MATCHES "/\\*")
            string(REGEX REPLACE "/\\*.*$" "" line "${line}")
            set(in_block TRUE)
        endif()
        string(REGEX REPLACE "//.*$" "" line "${line}")
        string(REPLACE "Colours::transparentBlack" "" line "${line}")
        string(REPLACE "Colours::transparentWhite" "" line "${line}")

        set(padded " ${line}")   # so a Colour at the start of the line has a character before it
        if(line MATCHES "${hex6}" OR line MATCHES "Colours::" OR line MATCHES "Colour::(from(RGB|HSV|HSL|FloatRGBA|String)|greyLevel)"
           OR padded MATCHES "[^A-Za-z0-9_]Colour[ \t]*[({][ \t]*([0-9(]|static_cast|(juce::)?uint32|std::uint32_t|unsigned|[A-Za-z_][A-Za-z0-9_:]*[ \t]*[)}])")
            string(STRIP "${original}" shown)
            string(REPLACE "<lb>" "[" shown "${shown}")
            string(REPLACE "<rb>" "]" shown "${shown}")
            file(RELATIVE_PATH rel "${root}" "${f}")
            list(APPEND offenders "${rel}:${line_no}: ${shown}")
        endif()
    endforeach()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " text)
    string(REPLACE "<semi>" ";" text "${text}")   # only now: a `;` restored earlier would split the list entries
    message(FATAL_ERROR "components/, render/ and the gallery must read colours from theme tokens (themeOf), but these lines write a colour literal:\n  ${text}")
endif()
message(STATUS "no colour literals in ${scanned} files")
