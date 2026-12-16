# Fails, naming each file, if anything under modules/openui_audio/ includes dsp_core or lists it as a module dependency:
# the bridge binds any juce::AudioProcessor, never the engine. Run as: cmake -P cmake/CheckOpenuiAudioNoDspCore.cmake
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE audio_files "${root}/modules/openui_audio/*.h" "${root}/modules/openui_audio/*.cpp")

set(offenders "")
foreach(f IN LISTS audio_files)
    file(STRINGS "${f}" hits REGEX "(^[ \t]*#[ \t]*include[ \t]*[<\"].*dsp_core)|(dependencies:.*dsp_core)")
    if(hits)
        list(APPEND offenders "${f}: ${hits}")
    endif()
endforeach()

if(offenders)
    list(JOIN offenders "\n  " text)
    message(FATAL_ERROR "modules/openui_audio/ must not depend on dsp_core, but these files do:\n  ${text}")
endif()
list(LENGTH audio_files n)
message(STATUS "modules/openui_audio/ does not use dsp_core (${n} files checked)")
