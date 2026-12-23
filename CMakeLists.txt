cmake_minimum_required(VERSION 3.22)
project(EQ2Clone VERSION 1.0.0)

# JUCE via FetchContent
include(FetchContent)
FetchContent_Declare(
  JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 7.0.12
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(EQ2Clone
    COMPANY_NAME "FLResearchClone"
    COMPANY_WEBSITE "https://github.com/JOSW3dev"
    COMPANY_EMAIL "dev@example.com"
    PLUGIN_MANUFACTURER_CODE FlCo
    PLUGIN_CODE Eq2C
    FORMATS VST3 Standalone
    PRODUCT_NAME "EQ2Clone"
    DESCRIPTION "Clean-room clone of Fruity Parametric EQ 2 (7-band IIR parametric equalizer)"
    VERSION "1.0.0"
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_generate_juce_header(EQ2Clone)

target_sources(EQ2Clone PRIVATE
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/PluginEditor.cpp
    src/PluginEditor.h
    src/EQ2Engine.cpp
    src/EQ2Engine.h
)

target_compile_definitions(EQ2Clone PRIVATE
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(EQ2Clone PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_processors
)

if (MSVC)
    target_compile_options(EQ2Clone PRIVATE /W4)
else()
    target_compile_options(EQ2Clone PRIVATE -Wall -Wextra -Wpedantic)
endif()
