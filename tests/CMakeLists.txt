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
    lang_tests/HostStateTests.cpp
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
    render_tests/BoundControlTests.cpp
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

# openui_audio: the parameter bridge over a stub processor and a headless Panel (no window). Reuses the render tests' harness.
openui_add_test_app(openui_audio_tests)
target_sources(openui_audio_tests PRIVATE
    openui_audio_tests/Main.cpp
    openui_audio_tests/BridgeTests.cpp
    openui_audio_tests/PadTests.cpp
    openui_audio_tests/KnobTests.cpp
    openui_audio_tests/RowLayoutTests.cpp
    openui_audio_tests/ProgressTests.cpp
    openui_audio_tests/WaveformTests.cpp
    openui_audio_tests/DeviceTests.cpp
    openui_audio_tests/KeyboardTests.cpp
    openui_audio_tests/ScopeTests.cpp
    openui_audio_tests/MeterTests.cpp
    openui_audio_tests/SpectrumTests.cpp
    openui_audio_tests/LoudnessMeterTests.cpp)
target_include_directories(openui_audio_tests PRIVATE render_tests)
target_link_libraries(openui_audio_tests PRIVATE openui_audio juce::juce_audio_processors)
target_compile_definitions(openui_audio_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1
    OPENUI_FACTORY_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/samples/factory")   # runDispatchLoopUntil
add_test(NAME openui_audio_tests COMMAND openui_audio_tests)
set_tests_properties(openui_audio_tests PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# modules/openui_audio/ binds any processor: no dsp_core include or dependency.
add_test(NAME openui_audio_no_dsp_core
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/cmake/CheckOpenuiAudioNoDspCore.cmake")

# dsp_core: the audio engine. Console app linking dsp_core only (no renderer, no GUI).
juce_add_console_app(dsp_tests PRODUCT_NAME dsp_tests)
target_compile_definitions(dsp_tests PRIVATE JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)   # runDispatchLoopUntil: message-thread time in tests
target_sources(dsp_tests PRIVATE
    dsp_tests/Main.cpp
    dsp_tests/ParameterTests.cpp
    dsp_tests/PadStoreTests.cpp
    dsp_tests/PadVoiceTests.cpp
    dsp_tests/PreviewPlayerTests.cpp
    dsp_tests/LinearEnvelopeTests.cpp
    dsp_tests/SynthTests.cpp
    dsp_tests/FxSlotTests.cpp
    dsp_tests/DriveLimiterTests.cpp
    dsp_tests/SequencerTests.cpp
    dsp_tests/MasterTests.cpp
    dsp_tests/AnalysisTests.cpp
    dsp_tests/LoudnessHistoryTests.cpp
    dsp_tests/FxTypeDefaultsTests.cpp
    dsp_tests/FxTempoTests.cpp
    dsp_tests/MidiRouterTests.cpp
    dsp_tests/EngineTests.cpp
    dsp_tests/EngineRoutingTests.cpp
    dsp_tests/EngineThreadTests.cpp)
target_link_libraries(dsp_tests
    PRIVATE
        dsp_core
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
add_test(NAME dsp_tests COMMAND dsp_tests)
set_tests_properties(dsp_tests PROPERTIES LABELS dsp_unit FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# dsp_alloc: heap events on the processing thread (spec 6). The counter is macOS-only; elsewhere the test reports
# Skipped (exit 77), never a pass. Linux/Windows counters: Milestone 8.
juce_add_console_app(dsp_alloc PRODUCT_NAME dsp_alloc)
target_compile_definitions(dsp_alloc PRIVATE JUCE_STANDALONE_APPLICATION=1)
if(APPLE)
    target_sources(dsp_alloc PRIVATE dsp_tests/Main.cpp dsp_tests/AllocCounter.cpp dsp_tests/EngineAllocTests.cpp)
else()
    target_sources(dsp_alloc PRIVATE dsp_tests/AllocSkipMain.cpp)
endif()
target_link_libraries(dsp_alloc
    PRIVATE
        dsp_core
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
add_test(NAME dsp_alloc COMMAND dsp_alloc)
set_tests_properties(dsp_alloc PROPERTIES LABELS dsp_rt SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# dsp_core/ is JUCE-GUI-free: no juce_gui*, juce_graphics or openui_juce include.
add_test(NAME dsp_core_gui_free
    COMMAND ${CMAKE_COMMAND} -P "${CMAKE_SOURCE_DIR}/dsp_core/cmake/CheckDspCoreGuiFree.cmake")
set_tests_properties(dsp_core_gui_free PROPERTIES LABELS dsp_unit)

# dsp_render: renders one scenario through one device for the Python measurements (tests/dsp).
juce_add_console_app(dsp_render PRODUCT_NAME dsp_render)
target_compile_definitions(dsp_render PRIVATE JUCE_STANDALONE_APPLICATION=1)
target_sources(dsp_render PRIVATE dsp/render/RenderMain.cpp dsp/render/Scenario.cpp)
target_include_directories(dsp_render PRIVATE ${CMAKE_SOURCE_DIR})
if(APPLE)   # heap events inside process(), for the G10 allocation row (dsp_alloc_g10); macOS counter only
    target_sources(dsp_render PRIVATE dsp_tests/AllocCounter.cpp)
    target_compile_definitions(dsp_render PRIVATE DSP_RENDER_COUNTS_ALLOCATIONS=1)
endif()
target_link_libraries(dsp_render
    PRIVATE
        dsp_core
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Measurement tests. Each task appends its spec test IDs to DSP_MEASURE_IDS.
# The venv is created once by hand (tests/dsp/README.md); without it a test is SKIPPED (77).
set(DSP_PYTHON "${CMAKE_BINARY_DIR}/dsp-venv/bin/python" CACHE FILEPATH "Python with NumPy for the DSP measurements")
set(DSP_MEASURE_IDS RUN0 RUN1 RUN_BLOCKED P10 P11 P12 P1 P2 P3 P4 P5 P6 P7 P8 P9 P13 S1 S2 S3 S4 S5 S6 E1 E2 E3 E4 E5 E6 E7 E8 E9 E10 E11 E12 E13 E14 E15 E16 Q1 Q2 Q3 Q4 M1 M2 M3 M4 A1 A2 A3 A4 A5 A6 X1 X2 X3 C1 R2)
foreach(id IN LISTS DSP_MEASURE_IDS)
    add_test(NAME dsp_measure_${id}
        COMMAND sh -c "test -x \"$0\" || exit 77; exec \"$0\" \"$@\"" "${DSP_PYTHON}"
            "${CMAKE_SOURCE_DIR}/tests/dsp/run.py" ${id} --render $<TARGET_FILE:dsp_render>)
    set_tests_properties(dsp_measure_${id} PROPERTIES LABELS dsp_measure SKIP_RETURN_CODE 77)
endforeach()

# A5 reads the EBU loudness test set from the folder named by SIXTEEN_EBU_DIR in the environment ctest runs in;
# ctest passes its environment to the test, so nothing is set here (never a path in the repo or the build).
# Unset or incomplete: the row reports BLOCKED and the test is skipped (77).

# The allocation row over the whole engine (spec 6, Task 13): G10 rendered with every device active, heap events
# inside process() counted by dsp_render. Same label as dsp_alloc; skipped (77) where the counter does not exist.
add_test(NAME dsp_alloc_g10
    COMMAND sh -c "test -x \"$0\" || exit 77; exec \"$0\" \"$@\"" "${DSP_PYTHON}"
        "${CMAKE_SOURCE_DIR}/tests/dsp/run.py" ALLOC_G10 --render $<TARGET_FILE:dsp_render>)
set_tests_properties(dsp_alloc_g10 PROPERTIES LABELS dsp_rt SKIP_RETURN_CODE 77)

# The RealtimeSanitizer gate (tests/rt/rtsan_gate.py): only in a -fsanitize=realtime build. Unsuppressed; every
# report must be the AudioProcessorGraph node callback lock (juce_AudioProcessorGraph.cpp:922/:924).
if(CMAKE_CXX_FLAGS MATCHES "sanitize=realtime")
    add_test(NAME dsp_rtsan_gate
        COMMAND "${DSP_PYTHON}" "${CMAKE_SOURCE_DIR}/tests/rt/rtsan_gate.py"
            $<TARGET_FILE:dsp_tests> $<TARGET_FILE:dsp_render>)
    set_tests_properties(dsp_rtsan_gate PROPERTIES LABELS dsp_rt)

    # Final review C1: host automation from the audio thread with a ParameterBridge alive. Only JUCE's own parameter
    # listener lock (juce_AudioProcessorParameter.cpp:113/:121) may be reported; see the script.
    add_test(NAME openui_audio_rtsan_gate
        COMMAND "${DSP_PYTHON}" "${CMAKE_SOURCE_DIR}/tests/rt/rtsan_bridge_gate.py" $<TARGET_FILE:openui_audio_tests>)
    set_tests_properties(openui_audio_rtsan_gate PROPERTIES LABELS dsp_rt)
endif()

# The bridge gate's sorting rule on hand-written reports (part 0 N2): runs in every build; skipped (77) without the venv.
add_test(NAME rtsan_bridge_gate_selftest
    COMMAND sh -c "test -x \"$0\" || exit 77; exec \"$0\" \"$@\"" "${DSP_PYTHON}"
        "${CMAKE_SOURCE_DIR}/tests/rt/test_rtsan_bridge_gate.py")
set_tests_properties(rtsan_bridge_gate_selftest PROPERTIES SKIP_RETURN_CODE 77)

# Task 7: the editor is Sixteen's window. It owns the Panel, the request controller and the tools, so every target that
# builds SixteenEditor.cpp builds these with it and links the two modules. Tests construct editors and never show them.
set(sixteen_editor_sources
    ${CMAKE_SOURCE_DIR}/apps/sixteen/AnalysisFeed.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/KeyStore.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/MasterCard.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/PadKeys.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/Recordings.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/RackOrder.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/RequestController.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenEditor.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenPrompt.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenTools.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SignalPathPanel.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/ui/EmptyPanel.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/ui/KeyPanel.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/ui/RequestBar.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/ui/StatusStrip.cpp)

function(sixteen_add_editor target)
    target_sources(${target} PRIVATE ${sixteen_editor_sources})
    target_compile_definitions(${target} PRIVATE OPENUI_IMAGE_LOADER_OFFLINE=1)
    target_link_libraries(${target} PRIVATE openui_juce openui_audio SixteenBrand)

    # The real recordings, as the app embeds them (apps/sixteen/CMakeLists.txt makes the target only when recordings/
    # holds .openui.txt files). Tests that inject their own lookup never see them.
    if(TARGET SixteenRecordings)
        target_compile_definitions(${target} PRIVATE SIXTEEN_HAS_RECORDINGS=1)
        target_link_libraries(${target} PRIVATE SixteenRecordings)
    else()
        target_compile_definitions(${target} PRIVATE SIXTEEN_HAS_RECORDINGS=0)
    endif()
endfunction()

# Row R2 through the product (Task 13 fix round 1): SixteenProcessor's own save and restore (apvts.replaceState),
# built from the plugin's sources as the instrument. No window is opened: the editor is never shown.
juce_add_console_app(sixteen_state_tests PRODUCT_NAME sixteen_state_tests)
target_compile_definitions(sixteen_state_tests PRIVATE
    JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JucePlugin_IsSynth=1 JucePlugin_Name="Sixteen")
target_sources(sixteen_state_tests PRIVATE
    dsp_tests/Main.cpp
    sixteen_tests/SixteenStateTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenProcessor.cpp)
target_link_libraries(sixteen_state_tests
    PRIVATE
        dsp_core
        SixteenKit
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
sixteen_add_editor(sixteen_state_tests)
add_test(NAME sixteen_state_tests COMMAND sixteen_state_tests)
set_tests_properties(sixteen_state_tests PROPERTIES LABELS dsp_unit FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# Laptop keys (Task 2): PadKeys, and the editor's key handling through seams. No window is ever opened.
juce_add_console_app(sixteen_keys_tests PRODUCT_NAME sixteen_keys_tests)
target_compile_definitions(sixteen_keys_tests PRIVATE
    JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JucePlugin_IsSynth=1 JucePlugin_Name="Sixteen")
target_sources(sixteen_keys_tests PRIVATE
    dsp_tests/Main.cpp
    sixteen_tests/SixteenKeysTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenProcessor.cpp)
target_link_libraries(sixteen_keys_tests
    PRIVATE
        dsp_core
        SixteenKit
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
sixteen_add_editor(sixteen_keys_tests)
add_test(NAME sixteen_keys_tests COMMAND sixteen_keys_tests)
set_tests_properties(sixteen_keys_tests PROPERTIES LABELS dsp_unit FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# Task 7: Sixteen's real processor through the parameter bridge (every parameter both ways) and the analysis feed. Built as
# the effect so a reference sine can enter at the input; the parameter list is the same for both targets. No window.
openui_add_test_app(sixteen_binding_tests)
target_compile_definitions(sixteen_binding_tests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_IsSynth=0 JucePlugin_Name="Sixteen FX")
target_sources(sixteen_binding_tests PRIVATE
    openui_audio_tests/Main.cpp
    sixteen_tests/SixteenBindingTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenProcessor.cpp)
target_include_directories(sixteen_binding_tests PRIVATE render_tests)
target_link_libraries(sixteen_binding_tests
    PRIVATE
        openui_audio
        dsp_core
        SixteenKit
        juce::juce_audio_utils)
sixteen_add_editor(sixteen_binding_tests)
add_test(NAME sixteen_binding_tests COMMAND sixteen_binding_tests)
set_tests_properties(sixteen_binding_tests PROPERTIES LABELS dsp_unit FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# Spec 1's effect layouts (stereo/stereo, mono/mono) through the product: the same sources built as the effect.
juce_add_console_app(sixteen_fx_tests PRODUCT_NAME sixteen_fx_tests)
target_compile_definitions(sixteen_fx_tests PRIVATE
    JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JucePlugin_IsSynth=0 JucePlugin_Name="Sixteen FX")
target_sources(sixteen_fx_tests PRIVATE
    dsp_tests/Main.cpp
    sixteen_tests/SixteenFxTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenProcessor.cpp)
target_link_libraries(sixteen_fx_tests
    PRIVATE
        dsp_core
        SixteenKit
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
sixteen_add_editor(sixteen_fx_tests)
add_test(NAME sixteen_fx_tests COMMAND sixteen_fx_tests)
set_tests_properties(sixteen_fx_tests PROPERTIES LABELS dsp_unit FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# Task 6: Sixteen's tools, the request controller (replay, and live against a 127.0.0.1 loopback server) and the saved
# panel source, through the plugin's own sources as the instrument. Headless Panel; no window. Recordings come from the
# synthetic fixture through the controller's injected lookup, never from recordings/.
openui_add_test_app(sixteen_request_tests)
target_compile_definitions(sixteen_request_tests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_IsSynth=1 JucePlugin_Name="Sixteen"
    SIXTEEN_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/sixteen_tests/fixtures")
target_sources(sixteen_request_tests PRIVATE
    openui_audio_tests/Main.cpp
    sixteen_tests/RequestTests.cpp
    sixteen_tests/EditorTests.cpp
    sixteen_tests/SignalPathTests.cpp
    sixteen_tests/RackPanelTests.cpp
    sixteen_tests/KeyStoreTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenProcessor.cpp)
target_include_directories(sixteen_request_tests PRIVATE render_tests transport_tests)
target_link_libraries(sixteen_request_tests
    PRIVATE
        openui_audio
        dsp_core
        SixteenKit
        juce::juce_audio_utils)
sixteen_add_editor(sixteen_request_tests)
add_test(NAME sixteen_request_tests COMMAND sixteen_request_tests)
set_tests_properties(sixteen_request_tests PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# Streamed HTTP and SSE splitting, against a loopback server on 127.0.0.1 (the only connection any test opens).
openui_add_test_app(transport_tests)
target_sources(transport_tests PRIVATE
    transport_tests/Main.cpp
    transport_tests/HttpStreamTests.cpp
    transport_tests/FormatTests.cpp
    transport_tests/StreamClientTests.cpp
    transport_tests/StoredMessageTests.cpp
    transport_tests/ReplayTests.cpp)
target_compile_definitions(transport_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 OPENUI_STREAM_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/transport_tests/fixtures")
add_test(NAME transport_tests COMMAND transport_tests)
set_tests_properties(transport_tests PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")

# examples/hello-openui (OPENUI_BUILD_EXAMPLES): its recording through the calls the app makes, headless; and the
# custom-components page quoting the example's Gauge. No window.
if(TARGET HelloOpenUIData)
    openui_add_test_app(hello_openui_tests)
    target_sources(hello_openui_tests PRIVATE
        openui_audio_tests/Main.cpp
        hello_openui_tests/HelloOpenUITests.cpp)
    target_compile_definitions(hello_openui_tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 OPENUI_REPO_ROOT="${CMAKE_SOURCE_DIR}")
    target_link_libraries(hello_openui_tests PRIVATE HelloOpenUIData)
    add_test(NAME hello_openui_tests COMMAND hello_openui_tests)
    set_tests_properties(hello_openui_tests PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
endif()

# R12: the exported LibrarySpecs (openui-spec.json, apps/sixteen/openui-spec.json) are current and the C++ system prompt
# matches the reference generator's goldens byte for byte. Links the kit for the manifest Sixteen's preamble names. No window.
openui_add_test_app(spec_export_tests)
target_sources(spec_export_tests PRIVATE
    openui_audio_tests/Main.cpp
    spec_export_tests/SpecExportTests.cpp
    ${CMAKE_SOURCE_DIR}/apps/sixteen/SixteenPrompt.cpp)
target_compile_definitions(spec_export_tests PRIVATE
    OPENUI_REPO_ROOT="${CMAKE_SOURCE_DIR}"
    OPENUI_SPEC_EXPORT_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/spec_export_tests/golden")
target_link_libraries(spec_export_tests PRIVATE openui_audio SixteenKit juce::juce_audio_processors)
add_test(NAME spec_export_tests COMMAND spec_export_tests)
set_tests_properties(spec_export_tests PROPERTIES FAIL_REGULAR_EXPRESSION "JUCE Assertion failure")
