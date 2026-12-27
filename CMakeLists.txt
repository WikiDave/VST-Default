cmake_minimum_required(VERSION 3.22)
project(VSTDefault VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
# Statische runtime: gebruikers hoeven geen Visual C++ Redistributable te installeren.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# Gedeelde instellingen voor elke plugin. `code` is de unieke plugincode van vier letters.
function(vst_default_plugin name code category)
    string(TOLOWER ${name} id)
    juce_add_plugin(${name}
        COMPANY_NAME "VST-Default"
        BUNDLE_ID com.vstdefault.${id}
        PLUGIN_MANUFACTURER_CODE Vstd
        PLUGIN_CODE ${code}
        FORMATS VST3 Standalone
        VST3_CATEGORIES Fx ${category}
        PRODUCT_NAME ${name})
    target_sources(${name} PRIVATE PluginProcessor.cpp PluginEditor.cpp)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/common)
    target_compile_definitions(${name} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${name}
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endfunction()

enable_testing()
add_subdirectory(plugins/Punch)
add_subdirectory(plugins/Shift)
add_subdirectory(plugins/Tune)
add_subdirectory(tests)
