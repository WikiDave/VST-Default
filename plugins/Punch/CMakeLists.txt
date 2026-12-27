juce_add_plugin(Punch
    COMPANY_NAME "VST-Default"
    BUNDLE_ID com.vstdefault.punch
    PLUGIN_MANUFACTURER_CODE Vstd
    PLUGIN_CODE Pnch
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Dynamics
    PRODUCT_NAME "Punch")

target_sources(Punch PRIVATE PluginProcessor.cpp PluginEditor.cpp)
target_compile_definitions(Punch PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Punch
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
