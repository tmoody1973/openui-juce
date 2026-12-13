# Fails, naming each file, if anything under dsp_core/ includes a JUCE GUI or graphics module,
# or the renderer module. Run as: cmake -P dsp_core/cmake/CheckDspCoreGuiFree.cmake
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(GLOB_RECURSE dsp_files "${root}/dsp_core/*.h" "${root}/dsp_core/*.cpp")

set(offenders "")
foreach(f IN LISTS dsp_files)
    file(STRINGS "${f}" hits REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"].*(juce_gui|juce_graphics|openui_juce)")
    if(hits)
        list(APPEND offenders "${f}: ${hits}")
    endif()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " text)
    message(FATAL_ERROR "dsp_core/ must not use GUI or renderer headers, but these files do:\n  ${text}")
endif()
list(LENGTH dsp_files n)
message(STATUS "dsp_core/ is GUI-free (${n} files checked)")
