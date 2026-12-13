# Fails, naming file:line, if a component or the render layer writes a colour as a literal instead of reading a theme token.
# Scans modules/openui_juce/components/ and modules/openui_juce/render/ recursively (theme/ is where the literals live).
# Run as: cmake -P cmake/CheckNoColourLiterals.cmake   (from any directory)
#
# A literal is, outside comments: a hex colour with six or more digits (0xffb71c1c), a named juce::Colours:: colour other than
# the two transparent ones, juce::Colour (digits...), or Colour::fromRGB / fromHSV / fromHSL / fromFloatRGBA / fromString.
# A line that needs one for a technical reason (not a theme colour) says why in a comment containing `literal-ok`.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE files
    "${root}/modules/openui_juce/components/*.cpp" "${root}/modules/openui_juce/components/*.h"
    "${root}/modules/openui_juce/render/*.cpp"     "${root}/modules/openui_juce/render/*.h")

set(hex6 "0x[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]")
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

        string(REGEX REPLACE "/\\*([^*]|\\*[^/])*\\*/" "" line "${line}")   # a comment closed on the same line
        if(line MATCHES "/\\*")
            string(REGEX REPLACE "/\\*.*$" "" line "${line}")
            set(in_block TRUE)
        endif()
        string(REGEX REPLACE "//.*$" "" line "${line}")
        string(REPLACE "Colours::transparentBlack" "" line "${line}")
        string(REPLACE "Colours::transparentWhite" "" line "${line}")

        if(line MATCHES "${hex6}" OR line MATCHES "Colours::" OR line MATCHES "Colour *\\([ \t]*[0-9]"
           OR line MATCHES "Colour::from(RGB|HSV|HSL|FloatRGBA|String)")
            string(STRIP "${line}" shown)
            string(REPLACE "<semi>" ";" shown "${shown}")
            string(REPLACE "<lb>" "[" shown "${shown}")
            string(REPLACE "<rb>" "]" shown "${shown}")
            file(RELATIVE_PATH rel "${root}" "${f}")
            list(APPEND offenders "${rel}:${line_no}: ${shown}")
        endif()
    endforeach()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " text)
    message(FATAL_ERROR "components/ and render/ must read colours from theme tokens (themeOf), but these lines write a colour literal:\n  ${text}")
endif()
message(STATUS "no colour literals in ${scanned} files")
