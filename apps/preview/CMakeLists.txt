# OpenUIPreview: streams an OpenUI Lang program into the renderer's Panel at an adjustable speed.
# Milestone 4 turns it into the component gallery. PreviewWindow.cpp is also linked into render_tests.

juce_add_gui_app(OpenUIPreview
    PRODUCT_NAME "OpenUI Preview"
    COMPANY_NAME "openui-juce"
    BUNDLE_ID "org.openui-juce.OpenUIPreview")

target_sources(OpenUIPreview PRIVATE
    Main.cpp
    PreviewWindow.cpp)

target_compile_definitions(OpenUIPreview PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:OpenUIPreview,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:OpenUIPreview,JUCE_VERSION>")

target_link_libraries(OpenUIPreview
    PRIVATE
        openui_juce
        juce::juce_core
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
