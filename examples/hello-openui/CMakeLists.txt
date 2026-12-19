# HelloOpenUI: the smallest app that streams an OpenUI panel (README.md). tests/hello_openui_tests checks the same recording.
juce_add_binary_data(HelloOpenUIData
    SOURCES hello.openui.txt
    NAMESPACE HelloOpenUIData
    HEADER_NAME HelloOpenUIData.h)

juce_add_gui_app(HelloOpenUI
    PRODUCT_NAME "Hello OpenUI"
    COMPANY_NAME "openui-juce"
    BUNDLE_ID "org.openui-juce.HelloOpenUI")

target_sources(HelloOpenUI PRIVATE Main.cpp Gauge.h)

target_compile_definitions(HelloOpenUI PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(HelloOpenUI
    PRIVATE
        openui_juce
        HelloOpenUIData
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
