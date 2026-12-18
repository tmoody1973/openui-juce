# Fails, naming each file, if anything under modules/openui_juce/lang/ or transport/ includes a JUCE GUI module.
# Run as: cmake -P cmake/CheckLangGuiFree.cmake   (from the repository root, or any directory)
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE lang_files "${root}/modules/openui_juce/lang/*" "${root}/modules/openui_juce/transport/*")

set(offenders "")
foreach(f IN LISTS lang_files)
    file(STRINGS "${f}" hits REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"].*(juce_gui|juce_graphics|juce_events)")
    if(hits)
        list(APPEND offenders "${f}: ${hits}")
    endif()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " text)
    message(FATAL_ERROR "lang/ and transport/ must use juce_core only, but these files include GUI headers:\n  ${text}")
endif()
list(LENGTH lang_files n)
message(STATUS "lang/ and transport/ are GUI-free (${n} files checked)")
