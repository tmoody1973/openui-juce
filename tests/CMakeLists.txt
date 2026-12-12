# The vendored spec must match the checksums written when it was vendored.
add_test(NAME spec_integrity
    COMMAND shasum -a 256 -c --quiet SHA256SUMS
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/spec")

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
    ${fixture_support_sources})
add_test(NAME lang_tests COMMAND lang_tests)

# Conformance runner over spec/fixtures/1.0. Reports a count; does not gate in M0.
openui_add_test_app(fixture_runner)
target_sources(fixture_runner PRIVATE
    fixture_runner/Main.cpp
    fixture_runner/LangAdapter.cpp
    fixture_runner/PrefixStream.cpp
    ${fixture_support_sources})
add_test(NAME fixtures COMMAND fixture_runner --area grammar --area entry --area streaming --require 18)
add_test(NAME prefix_stream COMMAND fixture_runner --prefix-stream --verbose)

# A JUCE assertion only logs in a test build; make any of them fail the test that logged it.
set_tests_properties(lang_tests fixtures prefix_stream PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
