cmake_minimum_required(VERSION 3.22)

project(AcidLabPlugins VERSION 0.27.0)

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

# Two plugins from one code base:
#   ACIDsquared  the acid synth (3 oscillators + a sampler, step sequencer)
#   HEARTBREAK   the drum machine (8 pads, per-lane sequencer)
# They share the DSP, the effects, the presets engine and the interface kit. -DACID_HEARTBREAK=1 picks the drum machine.
set(ACID_SOURCES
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
    Source/UI/MonsterThemes.h
    Source/UI/Monsters.h
    Source/UI/Electric.h
    Source/UI/Giants.h
    Source/UI/Cables.h
    Source/UI/Look/Raster.h
    Source/UI/Look/Simd.h
    Source/UI/Look/GlyphData.h
    Source/UI/Look/Letters.h
    Source/UI/Look/Objects.h
    Source/UI/Look/Character.h
    Source/UI/Look/Floor.h
    Source/UI/Look/Display.h
    Source/UI/Look/Scene.h
    Source/UI/Look/Renderer.h
    Source/UI/Look/Skin.h
    Source/UI/Look/Parts.h
    Source/UI/Look/PageFilter.h
    Source/UI/Look/PageSeq.h
    Source/UI/Look/PageOsc.h
    Source/UI/Look/PageMod.h
    Source/UI/Look/PageFx.h
    Source/UI/Look/PickerArt.h
    Source/UI/Look/Picker.h
    Source/UI/Look/Head.h
    Source/UI/Critters.h
    Source/UI/Look/Poster.h
    Source/UI/Look/Arms.h
    Source/UI/Look/Pages.h
    Source/UI/Look/Front.h
    Source/DSP/ChangeGate.h
    Source/DSP/ParamSpec.h
    Source/DSP/SpecCommon.h
    Source/DSP/SynthSpec.h
    Source/DSP/HbSpec.h
    Source/DSP/CommonParams.h
    Source/DSP/Filters.h
    Source/DSP/DspUtil.h
    Source/DSP/SynthParams.h
    Source/DSP/AcidVoice.h
    Source/DSP/AcidEngine.h
    Source/DSP/HbEngine.h
    Source/DSP/HostClock.h
    Source/DSP/SampleData.h
    Source/DSP/Pattern.h
    Source/DSP/Morph.h
    Source/DSP/MacroMatrix.h
    Source/DSP/Presets.h
    Source/DSP/SynthPresetData.h
    Source/DSP/HbPresetData.h
    Source/DSP/Randomizer.h
    Source/DSP/HbRandomizer.h
    Source/DSP/EngineGlue.h
    Source/DSP/Fx.h
    Source/DSP/Drums.h
    Source/DSP/DrumLibrary.h)

# the characters of the new look (tone maps; see tools/pack_character.py)
juce_add_binary_data(ACIDsquaredArt SOURCES
    Source/UI/Look/art/kraken.chr
    Source/UI/Look/art/skrim.chr
    Source/UI/Look/art/luna.chr
    Source/UI/Look/art/static.chr
    Source/UI/Look/art/maw.chr
    Source/UI/Look/art/razor.chr
    Source/UI/Look/art/agent.chr
    Source/UI/Look/art/megalodon.chr
    Source/UI/Look/art/ouroboros.chr
    Source/UI/Look/art/tall_kraken.chr
    Source/UI/Look/art/tall_skrim.chr
    Source/UI/Look/art/tall_luna.chr
    Source/UI/Look/art/tall_static.chr
    Source/UI/Look/art/tall_maw.chr
    Source/UI/Look/art/tall_razor.chr
    Source/UI/Look/art/tall_agent.chr
    Source/UI/Look/art/tall_megalodon.chr
    Source/UI/Look/art/tall_ouroboros.chr)
set_target_properties(ACIDsquaredArt PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

function(add_acid_plugin target productName bundleId pluginCode heartbreak)
    juce_add_plugin(${target}
        COMPANY_NAME            "AcidLab"
        BUNDLE_ID               ${bundleId}
        PLUGIN_MANUFACTURER_CODE Acdl
        PLUGIN_CODE             ${pluginCode}
        PRODUCT_NAME            "${productName}"
        FORMATS                 AU VST3 Standalone
        IS_SYNTH                TRUE
        NEEDS_MIDI_INPUT        TRUE
        NEEDS_MIDI_OUTPUT       FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        AU_MAIN_TYPE            kAudioUnitType_MusicDevice
        VST3_CATEGORIES         Instrument Synth)

    target_sources(${target} PRIVATE ${ACID_SOURCES})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)

    target_compile_definitions(${target} PUBLIC
        ACID_HEARTBREAK=${heartbreak}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

add_acid_plugin(ACIDsquared "ACIDsquared" com.acidlab.acidsquared Acs2 0)
add_acid_plugin(HEARTBREAK  "HEARTBREAK"  com.acidlab.heartbreak   Hbk1 1)
target_link_libraries(ACIDsquared PRIVATE ACIDsquaredArt)
