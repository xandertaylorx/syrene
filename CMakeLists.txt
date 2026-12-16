cmake_minimum_required (VERSION 3.22)
set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS")
project (Syrene VERSION 1.1.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set (CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option (SYRENE_INSTALL "Copy the plugin into your user plugin folders after building" OFF)
set (SYRENE_JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of downloading one")

if (SYRENE_JUCE_PATH)
    add_subdirectory ("${SYRENE_JUCE_PATH}" juce EXCLUDE_FROM_ALL)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
    FetchContent_MakeAvailable (JUCE)
endif()

# VST3 is the one format for every OS. Logic and GarageBand only load Audio Units, so macOS builds that too.
set (SYRENE_FORMATS VST3 Standalone)
if (APPLE)
    list (APPEND SYRENE_FORMATS AU)
endif()

juce_add_plugin (Syrene
    COMPANY_NAME "Syrene Audio"
    BUNDLE_ID "audio.syrene.vocal"
    PLUGIN_MANUFACTURER_CODE Syrn
    PLUGIN_CODE Syr1
    FORMATS ${SYRENE_FORMATS}
    PRODUCT_NAME "Syrene"
    DESCRIPTION "Complete vocal chain: tuning, voice shaping, harmonies, dynamics, warmth, echo and reverb"
    VST3_CATEGORIES Fx Pitch\ Shift Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Syrene processes your microphone in real time."
    COPY_PLUGIN_AFTER_BUILD ${SYRENE_INSTALL}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

juce_add_binary_data (SyreneAssets SOURCES Assets/Geist-Regular.ttf Assets/Geist-Medium.ttf)
set_target_properties (SyreneAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources (Syrene PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories (Syrene PUBLIC Source)
target_compile_definitions (Syrene PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

# Finite-math stays on: the DSP relies on isfinite checks, so full -ffast-math is not safe here.
if (MSVC)
    target_compile_options (Syrene PRIVATE $<$<CONFIG:Release>:/O2 /fp:contract>)
else()
    target_compile_options (Syrene PRIVATE $<$<CONFIG:Release>:-O3 -fno-math-errno -fno-trapping-math -fno-signed-zeros -fassociative-math>)
endif()

target_link_libraries (Syrene
    PRIVATE SyreneAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option (SYRENE_TESTS "Build the test and render tool" ON)
if (SYRENE_TESTS)
    enable_testing()
    juce_add_console_app (SyreneTests PRODUCT_NAME "SyreneTests")
    target_sources (SyreneTests PRIVATE Tests/Main.cpp)
    target_include_directories (SyreneTests PRIVATE $<TARGET_PROPERTY:Syrene,INTERFACE_INCLUDE_DIRECTORIES> $<TARGET_PROPERTY:SyreneAssets,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries (SyreneTests PRIVATE Syrene SyreneAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    add_test (NAME dsp COMMAND SyreneTests)
endif()
