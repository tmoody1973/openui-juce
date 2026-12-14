# The vendored spec must match the checksums written when it was vendored.
add_test(NAME spec_integrity
    COMMAND shasum -a 256 -c --quiet SHA256SUMS
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/spec")

# Vendored library, icons and the generated sources embedding them must match their checksums.
add_test(NAME vendor_integrity
    COMMAND shasum -a 256 -c --quiet SHA256SUMS
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/vendor")

# lang/ is juce_core only: no juce_gui*, juce_graphics or juce_events include.
add_test(NAME lang_gui_free
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/cmake/CheckLangGuiFree.cmake")

# components/ and render/ read colours from theme tokens, never from literals (MOO-948).
add_test(NAME theme_colour_literals
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/cmake/CheckNoColourLiterals.cmake")

# ...and corners from the theme radius tokens, never from literals (Theme.h: 2, 3 and 4 px in every theme; MOO-952).
add_test(NAME theme_corner_literals
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/cmake/CheckNoCornerLiterals.cmake")

set(fixture_support_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/fixture_runner/Compare.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/fixture_runner/FixtureCase.cpp")

function(openui_add_test_app target)
    juce_add_console_app(${target} PRODUCT_NAME ${target})
    target_compile_definitions(${target} PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        OPENUI_IMAGE_LOADER_OFFLINE=1
        OPENUI_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/spec/fixtures/1.0")
    target_link_libraries(${target}
        PRIVATE
            openui_juce
            juce::juce_core
            juce::juce_gui_basics
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endfunction()

# Unit tests for the language core and the fixture tooling.
openui_add_test_app(lang_tests)
target_sources(lang_tests PRIVATE
    lang_tests/Main.cpp
    lang_tests/CompareTests.cpp
    lang_tests/PrepareTests.cpp
    lang_tests/LexerTests.cpp
    lang_tests/SplitterTests.cpp
    lang_tests/ParserTests.cpp
    lang_tests/StreamParserTests.cpp
    lang_tests/ProgramTests.cpp
    lang_tests/SerializerTests.cpp
    lang_tests/HardeningTests.cpp
    lang_tests/SchemaTests.cpp
    lang_tests/ActionTests.cpp
    lang_tests/BuiltinTests.cpp
    lang_tests/ValidationTests.cpp
    lang_tests/MergeTests.cpp
    lang_tests/StoreTests.cpp
    lang_tests/RuntimeTests.cpp
    lang_tests/ActionRuntimeTests.cpp
    lang_tests/RuntimeSafetyTests.cpp
    lang_tests/StandardLibraryTests.cpp
    lang_tests/SourceIndexTests.cpp
    lang_tests/CarryForwardTests.cpp
    lang_tests/CardSlotTests.cpp
    ${fixture_support_sources})
add_test(NAME lang_tests COMMAND lang_tests)

# Conformance runner over spec/fixtures/1.0. Gates on the strict count: all 59 cases, each with
# its program check and, where the folder has interactions.json, its replay (decision 004).
openui_add_test_app(fixture_runner)
target_sources(fixture_runner PRIVATE
    fixture_runner/Main.cpp
    fixture_runner/LangAdapter.cpp
    fixture_runner/InteractionRunner.cpp
    fixture_runner/PrefixStream.cpp
    ${fixture_support_sources})
add_test(NAME fixtures COMMAND fixture_runner --require 59)
add_test(NAME prefix_stream COMMAND fixture_runner --prefix-stream --verbose)

# GUI unit tests for the renderer: registry, form validation, and later the reconciler and components.
openui_add_test_app(render_tests)
target_sources(render_tests PRIVATE
    render_tests/Main.cpp
    render_tests/RegistryTests.cpp
    render_tests/ReconcilerTests.cpp
    render_tests/PanelTests.cpp
    render_tests/LayoutTextTests.cpp
    render_tests/ButtonTests.cpp
    render_tests/FormTests.cpp
    render_tests/FormCarryTests.cpp
    render_tests/ChoiceTests.cpp
    render_tests/SliderTests.cpp
    render_tests/StillnessTests.cpp
    render_tests/TypingCarryTests.cpp
    render_tests/FixtureSweepTests.cpp
    render_tests/AccessibilityTests.cpp
    render_tests/GallerySmokeTests.cpp
    render_tests/GallerySweepTests.cpp
    render_tests/TextBlockTests.cpp
    render_tests/CardTests.cpp
    render_tests/ListTests.cpp
    render_tests/TableTests.cpp
    render_tests/EditableTableTests.cpp
    render_tests/EditableTableInteractionTests.cpp
    render_tests/ContainerStillnessTests.cpp
    render_tests/ContrastTests.cpp
    render_tests/DisclosureTests.cpp
    render_tests/CarouselTests.cpp
    render_tests/ModalTests.cpp
    render_tests/CarryForwardM5Tests.cpp
    render_tests/ImageLoaderTests.cpp
    render_tests/ImageTests.cpp
    render_tests/ThemeTests.cpp
    render_tests/ThemeSwitchTests.cpp
    render_tests/IntegrationM5Tests.cpp
    render_tests/ContactSheetTests.cpp
    render_tests/SnapshotTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/gallery/GalleryWindow.cpp
    ${CMAKE_SOURCE_DIR}/apps/gallery/GalleryCatalog.cpp
    ${CMAKE_SOURCE_DIR}/apps/gallery/SwatchSheet.cpp
    fixture_runner/FixtureCase.cpp)
# Milestone 5 tracks add their tests under these folders without touching this file; CONFIGURE_DEPENDS re-globs on every build.
file(GLOB openui_m5_render_tests CONFIGURE_DEPENDS render_tests/charts/*.cpp render_tests/markdown/*.cpp render_tests/cards/*.cpp)
target_sources(render_tests PRIVATE ${openui_m5_render_tests})
# The gallery app's window, catalogue and sample form (m3-rulings.md Ruling 25: one copy, owned by the app), and its embedded samples and fixtures.
target_include_directories(render_tests PRIVATE ${CMAKE_SOURCE_DIR}/apps/gallery)
target_link_libraries(render_tests PRIVATE GallerySamples GalleryFixtures)
# Only the test app: lets PanelTests pump the message loop (MessageManager::runDispatchLoopUntil).
target_compile_definitions(render_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
# Snapshot baselines (Task 4.3): where they live, and where a mismatch leaves its render (the build folder, never tests/snapshots).
target_compile_definitions(render_tests PRIVATE
    OPENUI_SNAPSHOTS_DIR="${CMAKE_SOURCE_DIR}/tests/snapshots"
    OPENUI_SNAPSHOT_FAILURES_DIR="${CMAKE_BINARY_DIR}/snapshot-failures")
add_test(NAME render_tests COMMAND render_tests)

# The baselines are pictures drawn by macOS's text and image code, so only macOS compares them. The label keeps the test out of the
# dev, asan and release presets; `ctest --preset snapshots` runs it.
if(APPLE)
    add_test(NAME snapshots COMMAND render_tests --test "Snapshots")
    set_tests_properties(snapshots PROPERTIES LABELS snapshots)
endif()

# A JUCE assertion only logs in a test build; make any of them fail the test that logged it.
set_tests_properties(lang_tests render_tests fixtures prefix_stream PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
if(APPLE)
    set_tests_properties(snapshots PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
endif()
