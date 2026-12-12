cmake_minimum_required(VERSION 3.22)

project(InstrumentHarmonizer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.9
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# DSP code with no JUCE dependency, shared by the plugin and the unit tests.
add_library(ih_dsp STATIC
    Source/dsp/Fft.cpp
    Source/dsp/PitchDetector.cpp
    Source/dsp/PitchTracker.cpp
    Source/dsp/PitchMarker.cpp
    Source/dsp/PsolaShifter.cpp
    Source/dsp/PsolaEngine.cpp
    Source/dsp/Presets.cpp
    Source/dsp/MidiMap.cpp
    Source/dsp/HarmonyVoice.cpp)
target_include_directories(ih_dsp PUBLIC Source)
set_target_properties(ih_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(ih_dsp PRIVATE /W4)
else()
    target_compile_options(ih_dsp PRIVATE -Wall -Wextra -Wconversion -Wshadow)
endif()

set(IH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND IH_FORMATS AU)
endif()

juce_add_plugin(InstrumentHarmonizer
    COMPANY_NAME             "Instrument Harmonizer"
    PRODUCT_NAME             "Instrument Harmonizer"
    BUNDLE_ID                com.instrumentharmonizer.plugin
    PLUGIN_MANUFACTURER_CODE Ihrm
    PLUGIN_CODE              Ihz1
    FORMATS                  ${IH_FORMATS}
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         TRUE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE
    VST3_CATEGORIES          Fx Pitch Shift
    AU_MAIN_TYPE             kAudioUnitType_MusicEffect)

target_sources(InstrumentHarmonizer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(InstrumentHarmonizer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(InstrumentHarmonizer
    PRIVATE
        ih_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Writes example WAV files: a synthetic brass phrase and a few harmonies.
add_executable(ih_render_demo Tools/RenderDemo.cpp)
target_link_libraries(ih_render_demo PRIVATE ih_dsp)

# Runs a WAV file (or the demo phrase) through the real plugin and writes the result.
add_executable(ih_render Tools/RenderPlugin.cpp)
target_include_directories(ih_render PRIVATE Source)
target_link_libraries(ih_render PRIVATE
    InstrumentHarmonizer
    juce::juce_audio_utils
    juce::juce_dsp)

option(IH_BUILD_TESTS "Build the unit tests" ON)
if(IH_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(Catch2)

    enable_testing()
    add_executable(ih_tests Tests/PitchDetectorTests.cpp Tests/PsolaTests.cpp Tests/VoiceTests.cpp Tests/MidiMapTests.cpp)
    target_include_directories(ih_tests PRIVATE Tests)
    target_link_libraries(ih_tests PRIVATE ih_dsp Catch2::Catch2WithMain)

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(ih_tests)

    # Tests that load the real plugin code (processor + editor).
    add_executable(ih_plugin_tests Tests/PluginTests.cpp)
    target_include_directories(ih_plugin_tests PRIVATE Tests Source)
    target_link_libraries(ih_plugin_tests PRIVATE
        InstrumentHarmonizer
        juce::juce_audio_utils
        juce::juce_dsp
        Catch2::Catch2WithMain)
    # The tests compare samples exactly on purpose (pass-through must be bit-exact).
    if(NOT MSVC)
        set_source_files_properties(Tests/PluginTests.cpp PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
    endif()
    catch_discover_tests(ih_plugin_tests)
endif()
