cmake_minimum_required(VERSION 3.22)
project(AngelVoice VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no VC++ redistributable needed

option(ANGEL_BUILD_TESTS "Build offline DSP test harness" OFF)

# JUCE: use ./JUCE if present, otherwise download it (needs internet only while building)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(ANGEL_SOURCES
    Source/PluginProcessor.cpp Source/PluginProcessor.h
    Source/PluginEditor.cpp    Source/PluginEditor.h
    Source/Parameters.cpp      Source/Parameters.h
    Source/PitchEngine.h Source/VoiceChain.h Source/FxChain.h Source/DspUtils.h Source/LookAndFeel.h)

juce_add_plugin(AngelVoice
    COMPANY_NAME "AngelAudio"
    PLUGIN_MANUFACTURER_CODE Angl
    PLUGIN_CODE Avox
    FORMATS VST3
    PRODUCT_NAME "ANGEL VOICE"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Pitch Shift
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AngelVoice PRIVATE ${ANGEL_SOURCES})

target_compile_definitions(AngelVoice PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(AngelVoice
    PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

if(MSVC)
    target_compile_options(AngelVoice PRIVATE /O2 /fp:fast)
else()
    target_compile_options(AngelVoice PRIVATE -O2)
endif()

if(ANGEL_BUILD_TESTS)
    juce_add_console_app(AngelTest PRODUCT_NAME "AngelTest")
    target_sources(AngelTest PRIVATE Tests/DspTest.cpp ${ANGEL_SOURCES})
    target_compile_definitions(AngelTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    juce_add_console_app(AngelUiSnapshot PRODUCT_NAME "AngelUiSnapshot")
    target_sources(AngelUiSnapshot PRIVATE Tests/UiSnapshot.cpp ${ANGEL_SOURCES})
    target_compile_definitions(AngelUiSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(AngelUiSnapshot PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
                                                  juce::juce_recommended_config_flags)
    target_link_libraries(AngelTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
                                           juce::juce_recommended_config_flags)
endif()
