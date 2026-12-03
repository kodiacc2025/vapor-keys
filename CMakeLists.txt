cmake_minimum_required(VERSION 3.22)
project(VaporKeys VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JUCE_DIR "" CACHE PATH "Pfad zu einem lokalen JUCE-Checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(VaporKeys
    COMPANY_NAME "Vapor Audio"
    BUNDLE_ID com.vaporaudio.vaporkeys
    PLUGIN_MANUFACTURER_CODE Vapr
    PLUGIN_CODE Vky1
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Vapor Keys"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Piano)

target_sources(VaporKeys PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(VaporKeys PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(VaporKeys
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(VAPOR_BUILD_TESTS "Build offline test app" OFF)
if(VAPOR_BUILD_TESTS)
    juce_add_console_app(VaporKeysTests PRODUCT_NAME "VaporKeysTests")
    target_sources(VaporKeysTests PRIVATE Tests/TestMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(VaporKeysTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Vapor Keys" JucePlugin_ProducesMidiOutput=1 JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1)
    target_link_libraries(VaporKeysTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics juce::juce_audio_formats)
endif()
