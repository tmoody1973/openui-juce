# Fails, naming file:line, if a component or the render layer gives a rounded rectangle a literal corner instead of a theme
# radius token (radiusSmall, radiusMedium, radiusLarge, read from themeOf in paint). Theme.h: 2, 3 and 4 px in every theme.
# Scans modules/openui_juce/components/ and modules/openui_juce/render/ recursively. Sibling of CheckNoColourLiterals.cmake.
# Run as: cmake -P cmake/CheckNoCornerLiterals.cmake   (from any directory)
#
# Outside comments, an offence is either:
#   - a one-line fillRoundedRectangle / addRoundedRectangle call whose last argument is a non-zero number, or a
#     drawRoundedRectangle call whose corner (the argument before the line thickness) is a non-zero number;
#   - a name ending in Radius or corner (a constant, an array or a field) set to a non-zero number.
# Zero is no corner. A pill's `height * 0.5f` is a shape, not a corner, and is not a number, so it passes.
# A line whose number is not a corner (a chart dot's size, a blur sigma) says why in a comment containing `radius-ok`.
# Ceiling: a call split over several lines, or a corner passed through a struct initialiser, is not seen.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE files
    "${root}/modules/openui_juce/components/*.cpp" "${root}/modules/openui_juce/components/*.h"
    "${root}/modules/openui_juce/render/*.cpp"     "${root}/modules/openui_juce/render/*.h")

set(num "([1-9][0-9]*(\\.[0-9]*)?|0?\\.[0-9]*[1-9][0-9]*)f?")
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

        if(line MATCHES "radius-ok")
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

        set(hit FALSE)
        if(line MATCHES "drawRoundedRectangle")
            if(line MATCHES ",[ \t]*${num}[ \t]*,[^,]*\\)")
                set(hit TRUE)
            endif()
        elseif(line MATCHES "(fill|add)RoundedRectangle")
            if(line MATCHES ",[ \t]*${num}[ \t]*\\)")
                set(hit TRUE)
            endif()
        endif()
        if(line MATCHES "([Rr]adius|[Cc]orner)[A-Za-z0-9_]*(<lb><rb>)?[ \t]*=[ \t]*{?[ \t]*${num}")
            set(hit TRUE)
        endif()

        if(hit)
            string(STRIP "${line}" shown)   # its ";" stays <semi> until the list is joined: a ";" would split the entry
            string(REPLACE "<lb>" "[" shown "${shown}")
            string(REPLACE "<rb>" "]" shown "${shown}")
            file(RELATIVE_PATH rel "${root}" "${f}")
            list(APPEND offenders "${rel}:${line_no}: ${shown}")
        endif()
    endforeach()
endforeach()

if(offenders)
    list(LENGTH offenders count)
    list(JOIN offenders "\n  " text)
    string(REPLACE "<semi>" ";" text "${text}")
    message(FATAL_ERROR "components/ and render/ must read corners from theme radius tokens (themeOf), but these ${count} lines write a literal corner:\n  ${text}")
endif()
message(STATUS "no corner literals in ${scanned} files")
