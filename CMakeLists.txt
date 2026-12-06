cmake_minimum_required(VERSION 3.22)
project(Lineage VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_COLOR_DIAGNOSTICS ON)

include(FetchContent)

set(LOCAL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Deps/JUCE")
if(EXISTS "${LOCAL_JUCE_DIR}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${LOCAL_JUCE_DIR}" CACHE PATH "" FORCE)
endif()

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.5
    GIT_SHALLOW    TRUE
)

include(FetchContent)

set(LOCAL_OPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Deps/opus-1.5.2")
if(EXISTS "${LOCAL_JUCE_DIR}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${LOCAL_JUCE_DIR}" CACHE PATH "" FORCE)
endif()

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

include(FetchContent)

set(LOCAL_CLAP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Deps/clap-juce-extensions")
if(EXISTS "${LOCAL_JUCE_DIR}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${LOCAL_JUCE_DIR}" CACHE PATH "" FORCE)
endif()

FetchContent_Declare(
    clap_juce_extensions
    GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
    GIT_TAG        main
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(clap_juce_extensions)

FetchContent_MakeAvailable(JUCE opus clap_juce_extensions)

if(WIN32)
    set(LINEAGE_JUCE_FORMATS VST3)
    set(LINEAGE_BUILD_CLAP TRUE)
elseif(APPLE)
    set(LINEAGE_JUCE_FORMATS VST3 AU)
    set(LINEAGE_BUILD_CLAP FALSE)
else() # Linux
    set(LINEAGE_JUCE_FORMATS "")
    set(LINEAGE_BUILD_CLAP TRUE)
endif()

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
    FORMATS ${LINEAGE_JUCE_FORMATS}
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

clap_juce_extensions_plugin(
    TARGET Lineage
    CLAP_ID "com.hangingpuppetaudio.lineage"
    CLAP_FEATURES audio-effect mastering limiter stereo
)
