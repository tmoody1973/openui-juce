# Sixteen: the example instrument. One codebase, two plugin targets, because hosts list
# instruments and effects separately. JucePlugin_IsSynth tells the code which one it is.

function(sixteen_add_plugin target product_name plugin_code is_synth)
    juce_add_plugin(${target}
        PRODUCT_NAME "${product_name}"
        COMPANY_NAME "openui-juce"
        BUNDLE_ID "org.openui-juce.${target}"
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
        NEEDS_CURL FALSE)

    target_sources(${target} PRIVATE
        SixteenProcessor.cpp
        SixteenEditor.cpp)

    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(${target}
        PRIVATE
            openui_juce
            dsp_core
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

sixteen_add_plugin(Sixteen   "Sixteen"    Sxti TRUE)
sixteen_add_plugin(SixteenFX "Sixteen FX" Sxtf FALSE)
