cmake_minimum_required(VERSION 3.22)
project(CineMast VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime so CineMast.exe runs without installing extra Microsoft redistributables
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE: use a local copy if CINEMAST_JUCE_DIR is set, otherwise download it
set(CINEMAST_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(CINEMAST_JUCE_DIR)
    add_subdirectory(${CINEMAST_JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(CineMast
    PRODUCT_NAME "CineMast"
    COMPANY_NAME "Shaud Mighty"
    BUNDLE_ID "com.shaudmighty.cinemast"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    VERSION ${PROJECT_VERSION})

target_sources(CineMast PRIVATE
    Source/Main.cpp
    Source/Engine.cpp
    Source/MainComponent.cpp)

target_compile_definitions(CineMast PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:CineMast,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:CineMast,JUCE_VERSION>")

target_link_libraries(CineMast PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
