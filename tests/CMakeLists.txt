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

set(fixture_support_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/fixture_runner/Compare.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/fixture_runner/FixtureCase.cpp")

function(openui_add_test_app target)
    juce_add_console_app(${target} PRODUCT_NAME ${target})
    target_compile_definitions(${target} PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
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
    lang_tests/MarkdownTests.cpp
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
    render_tests/PreviewSmokeTests.cpp
    render_tests/MarkdownRenderTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/preview/PreviewWindow.cpp
    fixture_runner/FixtureCase.cpp)
# The preview app's window and its sample form (Ruling 25: one copy, owned by the app).
target_include_directories(render_tests PRIVATE ${CMAKE_SOURCE_DIR}/apps/preview)
# Only the test app: lets PanelTests pump the message loop (MessageManager::runDispatchLoopUntil).
target_compile_definitions(render_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
add_test(NAME render_tests COMMAND render_tests)

# A JUCE assertion only logs in a test build; make any of them fail the test that logged it.
set_tests_properties(lang_tests render_tests fixtures prefix_stream PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
