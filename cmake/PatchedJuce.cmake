# JUCE is built from a patched copy of the fetched tree. The fetched tree (.cache/deps/juce-src) is shared by
# every worktree and preset and is never written to. Every patches/juce/*.patch is applied, in name order, to
# a copy in the build directory; a stamp keyed on the source path, the source's identity (git HEAD, so a GIT_TAG
# bump that updates the tree in place recopies) and each patch's SHA-256 skips the copy on later configures. A patch that does not apply stops the configure: JUCE is never built unpatched.
function(openui_patched_juce_dir source_dir out_var)
    set(dest "${CMAKE_BINARY_DIR}/_deps/juce-patched")
    set(stamp "${dest}/.openui-juce-patched")
    file(GLOB patches "${CMAKE_SOURCE_DIR}/patches/juce/*.patch")
    list(SORT patches)

    if(NOT patches)
        message(FATAL_ERROR "No JUCE patches in ${CMAKE_SOURCE_DIR}/patches/juce")
    endif()

    find_package(Git REQUIRED)
    set(identity "")
    if(EXISTS "${source_dir}/.git")
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${source_dir}" rev-parse HEAD
                        OUTPUT_VARIABLE identity OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
    if(identity STREQUAL "")
        file(SHA256 "${source_dir}/CMakeLists.txt" identity)   # not a checkout: project(JUCE VERSION ...) lives here
    endif()

    set(key "${source_dir}\n${identity}")
    foreach(patch IN LISTS patches)
        file(SHA256 "${patch}" hash)
        string(APPEND key "\n${patch} ${hash}")
    endforeach()

    set(old "")
    if(EXISTS "${stamp}")
        file(READ "${stamp}" old)
    endif()

    if(NOT old STREQUAL key)
        # JUCE's VST3 helper sub-builds cache the JUCE source path; configure regenerates them.
        file(REMOVE_RECURSE "${dest}" "${CMAKE_BINARY_DIR}/vst3_helpers")
        file(MAKE_DIRECTORY "${dest}/extras")
        # Only what the build reads: the top CMakeLists, the modules and the CMake helpers and juceaide.
        file(COPY "${source_dir}/CMakeLists.txt" "${source_dir}/LICENSE.md" "${source_dir}/modules" DESTINATION "${dest}")
        file(COPY "${source_dir}/extras/Build" DESTINATION "${dest}/extras")

        foreach(patch IN LISTS patches)
            # The ceiling keeps git from treating the copy as part of an enclosing repository.
            set(git ${CMAKE_COMMAND} -E env "GIT_CEILING_DIRECTORIES=${CMAKE_BINARY_DIR}/_deps" "${GIT_EXECUTABLE}")
            execute_process(COMMAND ${git} apply --whitespace=nowarn "${patch}"
                            WORKING_DIRECTORY "${dest}" RESULT_VARIABLE applied ERROR_VARIABLE error)
            execute_process(COMMAND ${git} apply --reverse --check "${patch}"
                            WORKING_DIRECTORY "${dest}" RESULT_VARIABLE present OUTPUT_QUIET ERROR_QUIET)

            if(NOT applied EQUAL 0 OR NOT present EQUAL 0)
                file(REMOVE_RECURSE "${dest}")
                message(FATAL_ERROR "JUCE patch ${patch} does not apply to ${source_dir}.\n${error}\n"
                                    "Refusing to build an unpatched JUCE: update the patch for this JUCE version.")
            endif()
        endforeach()

        file(WRITE "${stamp}" "${key}")
        message(STATUS "JUCE: copied ${source_dir} and applied ${patches}")
    endif()

    set(${out_var} "${dest}" PARENT_SCOPE)
endfunction()
