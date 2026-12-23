cmake_minimum_required(VERSION 3.22)
project(RotarySpeaker VERSION 0.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(RotarySpeaker
    COMPANY_NAME "Vule Audio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    BUNDLE_ID com.vuleaudio.hammondrotary
    PLUGIN_MANUFACTURER_CODE VukM
    PLUGIN_CODE Rsp2
    FORMATS AU VST3
    PRODUCT_NAME "Hammond Rotary"
)

juce_add_binary_data(RotaryAssets
    SOURCES
        Assets/background.jpg
)
set_target_properties(RotaryAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_sources(RotarySpeaker
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
)

target_compile_definitions(RotarySpeaker
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_WINDOWS=0
)

target_link_libraries(RotarySpeaker
    PRIVATE
        RotaryAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
