cmake_minimum_required(VERSION 3.22)

# Must be set BEFORE project() so the toolchain picks it up on first configure
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Still VERSION 1.0.1)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(COPY_AFTER_BUILD "Copy plugins to system folders after build" ON)
option(BUILD_TESTS "Build the DSP test harness" OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(JUCE)

# WebView UI — single self-contained HTML file, no npm build step.
# Own BinaryData namespace so it can't collide at link time (Tonic gotcha #2).
juce_add_binary_data(StillWebViewUI
    NAMESPACE StillWebUI
    HEADER_NAME StillWebUIBinary.h
    SOURCES
        ui/index.html
        JUCE/modules/juce_gui_extra/native/javascript/index.js
        JUCE/modules/juce_gui_extra/native/javascript/check_native_interop.js
)

if(APPLE)
    set(AAX_SDK_PATH "/Users/soda/Documents/aax-sdk-2-9-0")
    if(EXISTS "${AAX_SDK_PATH}")
        set(FORMATS VST3 AU AAX Standalone)
    else()
        message(WARNING "AAX SDK not found at ${AAX_SDK_PATH} — building without AAX")
        set(FORMATS VST3 AU Standalone)
    endif()
elseif(WIN32)
    set(AAX_SDK_PATH "C:/SDKs/aax-sdk-2-9-0")
    if(EXISTS "${AAX_SDK_PATH}")
        set(FORMATS VST3 AAX Standalone)
    else()
        set(FORMATS VST3 Standalone)
    endif()
else()
    set(FORMATS VST3 Standalone)
endif()

set(SOURCE_FILES
    Source/PluginProcessor.cpp
    Source/UI/WebViewEditor.cpp
)

juce_add_plugin(Still
    COMPANY_NAME "Carbonated Audio"
    PLUGIN_MANUFACTURER_CODE CbAu
    PLUGIN_CODE Stil
    FORMATS ${FORMATS}
    PRODUCT_NAME "Still"
    BUNDLE_ID "com.carbonatedaudio.still"

    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE

    NEEDS_WEBVIEW2 TRUE

    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD}

    VST3_CATEGORIES Fx Restoration
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_NoiseReduction
)

target_sources(Still PRIVATE ${SOURCE_FILES})

target_compile_definitions(Still
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_WEB_BROWSER=1
        JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
)

if(APPLE AND EXISTS "${AAX_SDK_PATH}")
    target_compile_definitions(Still PUBLIC
        JucePlugin_AAXLibs_path="${AAX_SDK_PATH}/Libs"
    )
endif()

target_link_libraries(Still
    PRIVATE
        StillWebViewUI
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

target_include_directories(Still PRIVATE Source)

if(BUILD_TESTS)
    juce_add_console_app(still_tests PRODUCT_NAME "still_tests")
    target_sources(still_tests PRIVATE Source/Tests/TestMain.cpp Source/Tests/RenderBattery.cpp)
    target_compile_definitions(still_tests PUBLIC _USE_MATH_DEFINES JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_include_directories(still_tests PRIVATE Source)
    target_link_libraries(still_tests PRIVATE
        juce::juce_dsp juce::juce_audio_basics juce::juce_audio_formats
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

if(BUILD_TESTS)
    juce_add_console_app(still_repro PRODUCT_NAME "still_repro")
    target_sources(still_repro PRIVATE Source/Tests/ReproBugs.cpp)
    target_compile_definitions(still_repro PUBLIC _USE_MATH_DEFINES JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_include_directories(still_repro PRIVATE Source)
    target_link_libraries(still_repro PRIVATE
        juce::juce_dsp juce::juce_audio_basics
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

if(MSVC)
    target_compile_options(Still PRIVATE /W4)
else()
    target_compile_options(Still PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(BUILD_TESTS)
    juce_add_console_app(still_hostcheck PRODUCT_NAME "still_hostcheck")
    target_sources(still_hostcheck PRIVATE Source/Tests/HostCheck.cpp)
    target_compile_definitions(still_hostcheck PUBLIC _USE_MATH_DEFINES
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1)
    target_include_directories(still_hostcheck PRIVATE Source)
    target_link_libraries(still_hostcheck PRIVATE
        juce::juce_audio_processors juce::juce_audio_formats juce::juce_audio_utils
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
