# Sixteen: the example instrument. One codebase, two plugin targets, because hosts list
# instruments and effects separately. JucePlugin_IsSynth tells the code which one it is.

# The factory kit and loops, embedded read-only (never copied into the repo or the bundle as files). The loops are
# there so the preview player can audition them (Amendment 15); they never load onto a pad.
file(GLOB sixteen_kit_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/factory/kit/*.wav")
file(GLOB sixteen_loop_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/factory/loops/*.wav")
juce_add_binary_data(SixteenKit
    SOURCES ${sixteen_kit_files} ${sixteen_loop_files} "${PROJECT_SOURCE_DIR}/samples/factory/manifest.json"
    NAMESPACE SixteenKitData
    HEADER_NAME SixteenKitData.h)

# Sixteen's lockup (apps/sixteen/brand/README.md), drawn at the left of the status strip.
juce_add_binary_data(SixteenBrand
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/brand/sixteen-lockup.svg"
    NAMESPACE SixteenBrandData
    HEADER_NAME SixteenBrandData.h)

# Recorded live replies for Replay (real Claude responses only; recordings/README.md). While none exist there is no
# SixteenRecordings target and findRecording finds nothing.
file(GLOB sixteen_recording_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/recordings/*.openui.txt")
if(sixteen_recording_files)
    juce_add_binary_data(SixteenRecordings
        SOURCES ${sixteen_recording_files}
        NAMESPACE SixteenRecordingsData
        HEADER_NAME SixteenRecordingsData.h)
    set(sixteen_has_recordings 1)
else()
    set(sixteen_has_recordings 0)
endif()

function(sixteen_add_plugin target product_name plugin_code is_synth)
    juce_add_plugin(${target}
        PRODUCT_NAME "${product_name}"
        COMPANY_NAME "openui-juce"
        BUNDLE_ID "org.openui-juce.${target}"
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/brand/sixteen-app-icon.png"
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT ${is_synth}
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Sxtn
        PLUGIN_CODE ${plugin_code}
        FORMATS AU VST3 Standalone
        NEEDS_WEB_BROWSER FALSE
        NEEDS_CURL FALSE
        # Notarisation needs the hardened runtime; the FX standalone reads the audio input, which macOS only
        # allows with the audio-input entitlement and a usage line (without it the app is quit on first input).
        HARDENED_RUNTIME_ENABLED TRUE
        HARDENED_RUNTIME_OPTIONS com.apple.security.device.audio-input
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Sixteen processes the audio from your input device.")

    target_sources(${target} PRIVATE
        AnalysisFeed.cpp
        KeyStore.cpp
        MasterCard.cpp
        PadKeys.cpp
        Recordings.cpp
        RackOrder.cpp
        RequestController.cpp
        SixteenProcessor.cpp
        SixteenEditor.cpp
        SixteenPrompt.cpp
        SixteenTools.cpp
        SignalPathPanel.cpp
        ui/EmptyPanel.cpp
        ui/KeyPanel.cpp
        ui/RequestBar.cpp
        ui/StatusStrip.cpp)

    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_compile_definitions(${target} PRIVATE SIXTEEN_HAS_RECORDINGS=${sixteen_has_recordings})

    if(sixteen_has_recordings)
        target_link_libraries(${target} PRIVATE SixteenRecordings)
    endif()

    target_link_libraries(${target}
        PRIVATE
            openui_juce
            openui_audio
            dsp_core
            SixteenKit
            SixteenBrand
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

sixteen_add_plugin(Sixteen   "Sixteen"    Sxti TRUE)
sixteen_add_plugin(SixteenFX "Sixteen FX" Sxtf FALSE)
