# OpenUIGallery: the component gallery. A list of every component sample and of the 59 conformance
# fixtures; choosing one streams it into the renderer's Panel at an adjustable speed (design 6.6).
# GalleryWindow.cpp and GalleryCatalog.cpp are also compiled into render_tests.

# Component samples: apps/gallery/samples/*.oui, embedded at build time.
file(GLOB gallery_sample_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/samples/*.oui")
list(SORT gallery_sample_files)
juce_add_binary_data(GallerySamples
    SOURCES ${gallery_sample_files}
    NAMESPACE GallerySamplesData
    HEADER_NAME GallerySamplesData.h)

# Conformance fixtures: read from spec/fixtures/1.0 (read-only, never copied) at build time. The binary data
# keeps only file names, and the cases share them (input.oui, chunks.json, patch.oui, validation.json), so
# GalleryFixtureIndex.inc lists each file's path relative to the fixtures folder in the same order as SOURCES
# (namedResourceList follows that order).
set(gallery_fixtures_root "${CMAKE_SOURCE_DIR}/spec/fixtures/1.0")
set(gallery_fixture_files)
foreach(file_name input.oui chunks.json patch.oui validation.json)
    file(GLOB found CONFIGURE_DEPENDS "${gallery_fixtures_root}/*/*/${file_name}")
    list(APPEND gallery_fixture_files ${found})
endforeach()
list(SORT gallery_fixture_files)

set(gallery_fixture_index "")
foreach(path IN LISTS gallery_fixture_files)
    file(RELATIVE_PATH relative "${gallery_fixtures_root}" "${path}")
    string(APPEND gallery_fixture_index "    \"${relative}\",\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/index/GalleryFixtureIndex.inc" CONTENT "${gallery_fixture_index}")

juce_add_binary_data(GalleryFixtures
    SOURCES ${gallery_fixture_files}
    NAMESPACE GalleryFixturesData
    HEADER_NAME GalleryFixturesData.h)
target_include_directories(GalleryFixtures INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/index")

juce_add_gui_app(OpenUIGallery
    PRODUCT_NAME "OpenUI Gallery"
    COMPANY_NAME "openui-juce"
    BUNDLE_ID "org.openui-juce.OpenUIGallery"
    HARDENED_RUNTIME_ENABLED TRUE)   # required for notarisation

target_sources(OpenUIGallery PRIVATE
    Main.cpp
    GalleryWindow.cpp
    GalleryCatalog.cpp
    SwatchSheet.cpp)

target_compile_definitions(OpenUIGallery PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:OpenUIGallery,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:OpenUIGallery,JUCE_VERSION>")

target_link_libraries(OpenUIGallery
    PRIVATE
        openui_juce
        GallerySamples
        GalleryFixtures
        juce::juce_core
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
