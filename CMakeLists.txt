# SPDX-License-Identifier: GPL-3.0-or-later
#
# SIGNALIZER - open-source audio analyser (VST3 / AU / Standalone)
# Built with JUCE (GPLv3) and C++20.

cmake_minimum_required (VERSION 3.22)

project (SIGNALIZER
         VERSION 1.0.0
         DESCRIPTION "Open-source system audio / DAW analyser"
         LANGUAGES C CXX)

#-------------------------------------------------------------------------------
# Global build settings
#-------------------------------------------------------------------------------
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)
set (CMAKE_POSITION_INDEPENDENT_CODE ON)
set (CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif ()

# The manual language list holds UTF-8 labels (Cyrillic, Greek, CJK, Arabic, Devanagari).
if (MSVC)
    add_compile_options (/utf-8)
endif ()

#-------------------------------------------------------------------------------
# Options
#-------------------------------------------------------------------------------
option (SIGNALIZER_BUILD_VST3        "Build the VST3 plugin"                              ON)
option (SIGNALIZER_BUILD_AU          "Build the Audio Unit (macOS only)"                   ON)
option (SIGNALIZER_BUILD_STANDALONE  "Build the standalone application"                   ON)
option (SIGNALIZER_COPY_PLUGINS_AFTER_BUILD
        "Copy the built plugins into the system plugin folder (dev only)"                 OFF)

set (SIGNALIZER_JUCE_PATH "" CACHE PATH
     "Path to a local JUCE checkout. Empty = download JUCE with FetchContent.")
set (SIGNALIZER_JUCE_TAG "8.0.9" CACHE STRING
     "JUCE git tag used when JUCE is downloaded")

#-------------------------------------------------------------------------------
# JUCE
#-------------------------------------------------------------------------------
if (SIGNALIZER_JUCE_PATH)
    if (NOT EXISTS "${SIGNALIZER_JUCE_PATH}/CMakeLists.txt")
        message (FATAL_ERROR "SIGNALIZER_JUCE_PATH does not point to a JUCE checkout: ${SIGNALIZER_JUCE_PATH}")
    endif ()

    add_subdirectory ("${SIGNALIZER_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    message (STATUS "SIGNALIZER: using local JUCE at ${SIGNALIZER_JUCE_PATH}")
else ()
    include (FetchContent)

    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${SIGNALIZER_JUCE_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE)

    FetchContent_MakeAvailable (JUCE)
    message (STATUS "SIGNALIZER: using JUCE ${SIGNALIZER_JUCE_TAG} from FetchContent")
endif ()

#-------------------------------------------------------------------------------
# Plugin formats
#
# One target produces every selected format. AU is an Apple-only format, so it
# is added only on macOS; VST3 and Standalone build on Windows, macOS and Linux.
#-------------------------------------------------------------------------------
set (SIGNALIZER_FORMATS "")

if (SIGNALIZER_BUILD_STANDALONE)
    list (APPEND SIGNALIZER_FORMATS Standalone)
endif ()

if (SIGNALIZER_BUILD_VST3)
    list (APPEND SIGNALIZER_FORMATS VST3)
endif ()

if (SIGNALIZER_BUILD_AU)
    if (APPLE)
        list (APPEND SIGNALIZER_FORMATS AU)
    else ()
        message (STATUS "SIGNALIZER: AU is a macOS format - skipped on this platform.")
    endif ()
endif ()

if (NOT SIGNALIZER_FORMATS)
    message (FATAL_ERROR "SIGNALIZER: no plugin format selected. Enable at least one of "
                         "SIGNALIZER_BUILD_VST3, SIGNALIZER_BUILD_AU, SIGNALIZER_BUILD_STANDALONE.")
endif ()

message (STATUS "SIGNALIZER: building formats: ${SIGNALIZER_FORMATS}")

juce_add_plugin (SIGNALIZER
    COMPANY_NAME                "SIGNALIZER"
    COMPANY_COPYRIGHT           "Copyright (C) 2026 PHITUNE"
    BUNDLE_ID                   "com.signalizer.signalizer"
    PLUGIN_MANUFACTURER_CODE    Sglr
    PLUGIN_CODE                 Sg1z
    PRODUCT_NAME                "SIGNALIZER"
    DESCRIPTION                 "System audio and DAW analyser"
    FORMATS                     ${SIGNALIZER_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${SIGNALIZER_COPY_PLUGINS_AFTER_BUILD}
    VST3_CATEGORIES             "Fx"
    # The standalone app captures audio input (microphone permission on macOS).
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT    "SIGNALIZER analyses audio from the selected input." )

#-------------------------------------------------------------------------------
# User interface assets (logo) as BinaryData
#-------------------------------------------------------------------------------
# The user manual is embedded, so the MANUAL button works in the plugin and in
# the standalone app without any extra file next to the program.
juce_add_binary_data (SIGNALIZER_Assets
    SOURCES
        "LOGO - SIGNALIZER.png"
        "Manual/SIGNALIZER-User-Manual.pdf")

#-------------------------------------------------------------------------------
# Sources
#-------------------------------------------------------------------------------
target_sources (SIGNALIZER PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/analysis/AudioRingBuffer.h
    Source/dsp/SpectrumAnalyzerDSP.cpp
    Source/dsp/SpectrumAnalyzerDSP.h
    Source/gui/HeaderControls.cpp
    Source/gui/HeaderControls.h
    Source/gui/ManualLanguages.cpp
    Source/gui/ManualLanguages.h
    Source/gui/SettingsPanel.cpp
    Source/gui/SettingsPanel.h
    Source/gui/SignalizerLookAndFeel.cpp
    Source/gui/SignalizerLookAndFeel.h
    Source/gui/SpectrumCanvas.cpp
    Source/gui/SpectrumCanvas.h
    Source/standalone/StandaloneAudioSetup.h
    Source/standalone/StandaloneAudioSetup.cpp
    Source/standalone/SystemAudioCapture.h
    Source/standalone/SystemAudioCapture.cpp )

target_include_directories (SIGNALIZER PRIVATE Source)

target_compile_definitions (SIGNALIZER PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries (SIGNALIZER
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        SIGNALIZER_Assets
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Windows: WASAPI lives in Mmdevapi.dll, COM helpers in ole32.
if (WIN32)
    target_link_libraries (SIGNALIZER PRIVATE mmdevapi ole32)
endif ()

# macOS: CoreAudio HAL device access for the system audio input.
if (APPLE)
    target_link_libraries (SIGNALIZER PRIVATE
        "-framework AudioToolbox"
        "-framework AudioUnit"
        "-framework CoreAudio"
        "-framework CoreFoundation")
endif ()

#-------------------------------------------------------------------------------
# User manuals next to the standalone app (local Windows builds)
#-------------------------------------------------------------------------------
# SettingsPanel looks in <exe folder>/Manuals before %APPDATA%\SIGNALIZER\Manuals.
# The manuals are copied on every build of the standalone target, so a local build
# always shows the current PDFs and older copies in the user data folder never win.
if (WIN32 AND SIGNALIZER_BUILD_STANDALONE)
    add_custom_target (SIGNALIZER_CopyManuals ALL
        COMMAND ${CMAKE_COMMAND} -E remove_directory
                "$<TARGET_FILE_DIR:SIGNALIZER_Standalone>/Manuals"
        COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:SIGNALIZER_Standalone>/Manuals"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/Manual/pdf"
                "$<TARGET_FILE_DIR:SIGNALIZER_Standalone>/Manuals"
        COMMENT "Copying user manuals next to SIGNALIZER.exe"
        VERBATIM)

    add_dependencies (SIGNALIZER_Standalone SIGNALIZER_CopyManuals)
endif ()

#-------------------------------------------------------------------------------
# DSP self test
#
# Small console app: a band limited sawtooth runs through SpectrumAnalyzerDSP,
# prints the peak of every harmonic and fails when the line is not flat.
#-------------------------------------------------------------------------------
option (SIGNALIZER_BUILD_SELFTEST "Build the DSP self test console app" ON)

if (SIGNALIZER_BUILD_SELFTEST)
    juce_add_console_app (SIGNALIZER_SelfTest
        PRODUCT_NAME "SIGNALIZER SelfTest")

    target_sources (SIGNALIZER_SelfTest PRIVATE
        Source/dsp/SpectrumAnalyzerDSP.cpp
        Source/dsp/SpectrumAnalyzerDSP.h
        Tests/SpectrumAnalyzerSelfTest.cpp)

    target_include_directories (SIGNALIZER_SelfTest PRIVATE Source)

    target_compile_definitions (SIGNALIZER_SelfTest PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1)

    target_link_libraries (SIGNALIZER_SelfTest
        PRIVATE
            juce::juce_dsp
            juce::juce_audio_basics
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif ()

#-------------------------------------------------------------------------------
# Manual screenshots
#
# Renders the real editor with synthetic audio and writes the figures of the
# user manual. Console app, no audio device, no desktop window.
#-------------------------------------------------------------------------------
option (SIGNALIZER_BUILD_MANUALSHOTS "Build the manual screenshot tool" OFF)

if (SIGNALIZER_BUILD_MANUALSHOTS)
    juce_add_console_app (SIGNALIZER_ManualShots
        PRODUCT_NAME "SIGNALIZER ManualShots")

    target_sources (SIGNALIZER_ManualShots PRIVATE Tests/ManualScreenshots.cpp)

    target_include_directories (SIGNALIZER_ManualShots PRIVATE Source)

    target_compile_definitions (SIGNALIZER_ManualShots PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=0)

    target_link_libraries (SIGNALIZER_ManualShots
        PRIVATE
            SIGNALIZER
            juce::juce_gui_basics
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif ()

#-------------------------------------------------------------------------------
# End to end level test
#
# Runs a calibrated sine through the real processBlock() path and prints the dB
# value of the spectrum frame. Guards the absolute level of the plugin itself.
#-------------------------------------------------------------------------------
option (SIGNALIZER_BUILD_PATHTEST "Build the processBlock level test console app" ON)

if (SIGNALIZER_BUILD_PATHTEST)
    juce_add_console_app (SIGNALIZER_PathTest
        PRODUCT_NAME "SIGNALIZER PathTest")

    target_sources (SIGNALIZER_PathTest PRIVATE Tests/ProcessBlockPathTest.cpp)

    target_include_directories (SIGNALIZER_PathTest PRIVATE Source)

    target_compile_definitions (SIGNALIZER_PathTest PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=0)

    target_link_libraries (SIGNALIZER_PathTest
        PRIVATE
            SIGNALIZER
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif ()
