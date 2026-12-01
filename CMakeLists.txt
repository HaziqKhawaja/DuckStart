cmake_minimum_required(VERSION 3.22)

project(DuckStart VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build Apple Silicon / native architecture cleanly on macOS
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment version")
endif()

# Prefer local JUCE checkout if present; otherwise fetch JUCE 8 automatically
set(LOCAL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE")
if(EXISTS "${LOCAL_JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE at ${LOCAL_JUCE_DIR}")
    add_subdirectory("${LOCAL_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.6
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Pure DSP static library (zero JUCE GUI dependency; easy to unit-test)
add_library(DuckStartDSP STATIC
    Source/dsp/BandSplitCrossover.h
    Source/dsp/DuckCurve.h
    Source/dsp/DuckEngine.h
    Source/dsp/DuckEngine.cpp
    Source/dsp/OscilloscopeBuffer.h
)

target_include_directories(DuckStartDSP PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)

# Audio Plugin target (VST3, AU on macOS, and Standalone)
option(DUCKSTART_COPY_PLUGIN "Automatically copy built plugins into system plugin folders" ON)

set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(DuckStart
    COMPANY_NAME "DuckStart Audio"
    BUNDLE_ID "com.duckstartaudio.duckstart"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${DUCKSTART_COPY_PLUGIN}
    PLUGIN_MANUFACTURER_CODE Dkst
    PLUGIN_CODE Dkst
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "DuckStart"
    VST3_CATEGORIES "Fx" "Dynamics"
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "DuckStart uses audio input to process live audio in Standalone mode."
)

target_sources(DuckStart PRIVATE
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/ui/LookAndFeel.h
    Source/ui/OscilloscopeView.h
    Source/ui/CurveThumbnailButton.h
)

target_compile_definitions(DuckStart PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(DuckStart PRIVATE
    DuckStartDSP
    juce::juce_audio_utils
    juce::juce_dsp
PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

if(APPLE AND TARGET DuckStart_Standalone)
    add_custom_command(TARGET DuckStart_Standalone POST_BUILD
        COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:DuckStart_Standalone>"
        COMMENT "Ad-hoc signing DuckStart Standalone app bundle"
    )
endif()

# Unit Tests for pure DSP engine
enable_testing()

add_executable(DuckStartTests
    Tests/DuckEngineTests.cpp
)

target_link_libraries(DuckStartTests PRIVATE DuckStartDSP)

add_test(NAME DuckStartDSPTests COMMAND DuckStartTests)
