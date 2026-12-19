cmake_minimum_required(VERSION 3.22)

project(openui_juce VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The sources are UTF-8 (test strings such as "é"); MSVC otherwise reads them in the system code page.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# JUCE is fetched once into .cache/ and shared by every build preset.
# Must be cached before include(FetchContent), which otherwise defines its own default.
set(FETCHCONTENT_BASE_DIR "${CMAKE_SOURCE_DIR}/.cache/deps" CACHE PATH "Shared download dir for dependencies")
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  openui-populate-only)   # no CMakeLists there: MakeAvailable fetches but does not add JUCE
FetchContent_MakeAvailable(JUCE)

# The build uses a patched copy (patches/juce/, cmake/PatchedJuce.cmake), never the shared tree itself.
include(cmake/PatchedJuce.cmake)
openui_patched_juce_dir("${juce_SOURCE_DIR}" juce_patched_dir)
message(STATUS "JUCE: building the patched copy at ${juce_patched_dir}")
add_subdirectory("${juce_patched_dir}" "${CMAKE_BINARY_DIR}/_deps/juce-patched-build")

juce_add_module("${CMAKE_SOURCE_DIR}/modules/openui_juce")
juce_add_module("${CMAKE_SOURCE_DIR}/modules/openui_audio")
juce_add_module("${CMAKE_SOURCE_DIR}/dsp_core")

add_subdirectory(apps/sixteen)
add_subdirectory(apps/gallery)

# examples/: small apps that use only the renderer's public API. On by default; CI's macOS job builds them with everything else.
option(OPENUI_BUILD_EXAMPLES "Build the examples under examples/" ON)
if(OPENUI_BUILD_EXAMPLES)
    add_subdirectory(examples/hello-openui)
endif()

enable_testing()
add_subdirectory(tests)
