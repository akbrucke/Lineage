cmake_minimum_required(VERSION 3.22)
project(Lineage VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.5
    GIT_SHALLOW    TRUE
)

include(FetchContent)
FetchContent_Declare(
    opus
    GIT_REPOSITORY https://gitlab.xiph.org/xiph/opus.git
    GIT_TAG        v1.5.2
    GIT_SHALLOW    TRUE
)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING  OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(JUCE opus)

juce_add_plugin(Lineage
    COMPANY_NAME "Hanging Puppet Audio"
    VST3_CATEGORIES Fx Dynamics Limiter
    BUNDLE_ID "com.hangingpuppetaudio.Lineage"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE HpAu
    PLUGIN_CODE Lnag
    FORMATS VST3 CLAP
    PRODUCT_NAME "Lineage"
)

# Generates JuceHeader.h and automatically adds its output directory to the target's include paths
juce_generate_juce_header(Lineage)

juce_add_binary_data(PluginAssets
    SOURCES
        Resources/EBGaramond.ttf
        Resources/EBGaramondItalic.ttf
        Resources/Inter.ttf
)

target_sources(Lineage PRIVATE
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/PresetManager.h
    Source/DualStageGainComputer.h
    Source/LineageLimiter.h
    Source/TransientAnalyzer.h
    Source/TruePeakDetector.h
    Source/DitherProcessor.h
)

target_compile_definitions(Lineage PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Lineage PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    opus
PUBLIC
    PluginAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)