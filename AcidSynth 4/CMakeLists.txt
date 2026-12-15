cmake_minimum_required(VERSION 3.22)

project(AcidSynth VERSION 0.4.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Universal binary (Apple Silicon + Intel) so it loads in Logic on either kind of Mac
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)

# JUCE is downloaded automatically at configure time, nothing to install by hand
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(AcidSynth
    COMPANY_NAME            "AcidLab"
    BUNDLE_ID               com.acidlab.acidsynth
    PLUGIN_MANUFACTURER_CODE Acdl
    PLUGIN_CODE             Acs1
    PRODUCT_NAME            "AcidSynth"
    FORMATS                 AU VST3 Standalone
    IS_SYNTH                TRUE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE            kAudioUnitType_MusicDevice
    VST3_CATEGORIES         Instrument Synth)

target_sources(AcidSynth PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Parameters.h
    Source/UI/TELookAndFeel.h
    Source/UI/Widgets.h
    Source/UI/Views.h
    Source/UI/Pages.h
    Source/UI/DrumsPage.h
    Source/UI/ThemePanel.h
    Source/DSP/ParamSpec.h
    Source/DSP/Filters.h
    Source/DSP/DspUtil.h
    Source/DSP/SynthParams.h
    Source/DSP/AcidVoice.h
    Source/DSP/AcidEngine.h
    Source/DSP/Pattern.h
    Source/DSP/Morph.h
    Source/DSP/MacroMatrix.h
    Source/DSP/Presets.h
    Source/DSP/Randomizer.h
    Source/DSP/EngineGlue.h
    Source/DSP/Fx.h
    Source/DSP/Drums.h
    Source/DSP/DrumLibrary.h)

target_compile_definitions(AcidSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(AcidSynth
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
