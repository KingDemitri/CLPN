cmake_minimum_required(VERSION 3.22)
project(CLPN VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(CLPN_BUILD_TESTS "Build the headless test app" OFF)
option(CLPN_MINIMAL_X11 "Build without Xrandr/Xinerama/Xcursor headers (local Linux only)" OFF)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(CLPN
    COMPANY_NAME "KingDemitri"
    PRODUCT_NAME "CLPN"
    PLUGIN_MANUFACTURER_CODE Kdmt
    PLUGIN_CODE Clpn
    FORMATS VST3 AU Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(CLPN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(CLPN PRIVATE ${CLPN_SOURCES})
target_include_directories(CLPN PRIVATE Source engine)

set(CLPN_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_ALSA=0
    JUCE_JACK=0)
if(CLPN_BUILD_TESTS)
    list(APPEND CLPN_DEFS JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
if(CLPN_MINIMAL_X11)
    list(APPEND CLPN_DEFS JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()
target_compile_definitions(CLPN PUBLIC ${CLPN_DEFS})

target_link_libraries(CLPN
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(NOT WIN32)
    target_link_libraries(CLPN PUBLIC juce::juce_recommended_lto_flags)
endif()

if(CLPN_BUILD_TESTS)
    juce_add_console_app(CLPNTests PRODUCT_NAME "CLPNTests")
    target_sources(CLPNTests PRIVATE Tests/TestMain.cpp)
    target_include_directories(CLPNTests PRIVATE Source engine ${juce_SOURCE_DIR}/modules)
    target_compile_definitions(CLPNTests PRIVATE ${CLPN_DEFS} JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_MODULE_AVAILABLE_juce_core=1 JUCE_MODULE_AVAILABLE_juce_events=1 JUCE_MODULE_AVAILABLE_juce_data_structures=1
        JUCE_MODULE_AVAILABLE_juce_graphics=1 JUCE_MODULE_AVAILABLE_juce_gui_basics=1 JUCE_MODULE_AVAILABLE_juce_gui_extra=1
        JUCE_MODULE_AVAILABLE_juce_audio_basics=1 JUCE_MODULE_AVAILABLE_juce_audio_processors=1 JUCE_MODULE_AVAILABLE_juce_audio_formats=1
        JUCE_MODULE_AVAILABLE_juce_audio_devices=1 JUCE_MODULE_AVAILABLE_juce_audio_utils=1 JUCE_MODULE_AVAILABLE_juce_dsp=1)
    target_link_libraries(CLPNTests PRIVATE CLPN juce::juce_recommended_config_flags)
    if(UNIX AND NOT APPLE)
        target_link_libraries(CLPNTests PRIVATE X11)
    endif()
endif()
