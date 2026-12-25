cmake_minimum_required(VERSION 3.22)

# Must be set before project() to reach the compiler checks.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS to support")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(VISOR VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(VISOR_JUCE_PATH "" CACHE PATH "Local JUCE checkout (downloaded when empty)")
option(VISOR_SHOTS "Build the screenshot tool and the headless host tests" OFF)

# Linux only (tests and screenshots): JUCE's own build helper must not look for
# X11 extension headers that a headless machine may not have.
if(UNIX AND NOT APPLE)
    set(ENV{CXXFLAGS} "$ENV{CXXFLAGS} -DJUCE_USE_XRANDR=0 -DJUCE_USE_XINERAMA=0 -DJUCE_USE_XCURSOR=0")
endif()

if(VISOR_JUCE_PATH)
    add_subdirectory("${VISOR_JUCE_PATH}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

file(GLOB_RECURSE VISOR_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp")
file(GLOB VISOR_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/OFL.txt")
juce_add_binary_data(VisorAssets SOURCES ${VISOR_ASSETS})

set(VISOR_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(UNIX AND NOT APPLE)
    list(APPEND VISOR_DEFINITIONS
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()

# ---- the two plugins ---------------------------------------------------------
function(add_visor_plugin target productName bundleId pluginCode keys)
    if(keys)
        set(auType kAudioUnitType_MusicEffect)   # aumf
        set(midiIn TRUE)
    else()
        set(auType kAudioUnitType_Effect)        # aufx
        set(midiIn FALSE)
    endif()

    juce_add_plugin(${target}
        COMPANY_NAME                "Visor Audio"
        BUNDLE_ID                   ${bundleId}
        PLUGIN_MANUFACTURER_CODE    Vsr1
        PLUGIN_CODE                 ${pluginCode}
        PRODUCT_NAME                "${productName}"
        DESCRIPTION                 "${productName} vocoder"
        FORMATS                     AU VST3
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            ${midiIn}
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE
        AU_MAIN_TYPE                ${auType}
        VST3_CATEGORIES             Fx)

    target_sources(${target} PRIVATE ${VISOR_SOURCES})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    target_compile_definitions(${target} PUBLIC VISOR_KEYS=${keys} ${VISOR_DEFINITIONS})
    target_link_libraries(${target}
        PRIVATE
            VisorAssets
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

add_visor_plugin(VISOR     "VISOR"      com.visoraudio.visor     Visr 0)
add_visor_plugin(VISORKeys "VISOR Keys" com.visoraudio.visorkeys VisK 1)

# ---- headless tools ----------------------------------------------------------
if(VISOR_SHOTS)
    function(add_visor_tool target source keys)
        juce_add_console_app(${target} PRODUCT_NAME "${target}")
        target_sources(${target} PRIVATE "${source}" ${VISOR_SOURCES})
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
        target_compile_definitions(${target} PRIVATE
            VISOR_KEYS=${keys} ${VISOR_DEFINITIONS}
            JUCE_MODAL_LOOPS_PERMITTED=1
            JUCE_STANDALONE_APPLICATION=1
            VISOR_VOICE_WAV="${CMAKE_CURRENT_BINARY_DIR}/singing.wav")
        target_link_libraries(${target}
            PRIVATE
                VisorAssets
                juce::juce_audio_processors
                juce::juce_audio_formats
                juce::juce_gui_basics
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
    endfunction()

    add_visor_tool(shot           tests/shot.cpp      0)
    add_visor_tool(shot_keys      tests/shot.cpp      1)
    add_visor_tool(host_test      tests/host_test.cpp 0)
    add_visor_tool(host_test_keys tests/host_test.cpp 1)

    # test vocal for the screenshots
    find_program(FFMPEG ffmpeg)
    set(voiceSource "")
    if(VISOR_JUCE_PATH)
        set(voiceSource "${VISOR_JUCE_PATH}/examples/Assets/singing.ogg")
    elseif(juce_SOURCE_DIR)
        set(voiceSource "${juce_SOURCE_DIR}/examples/Assets/singing.ogg")
    endif()
    if(FFMPEG AND EXISTS "${voiceSource}")
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/singing.wav"
            COMMAND "${FFMPEG}" -y -loglevel error -i "${voiceSource}" -ac 1 -ar 48000 "${CMAKE_CURRENT_BINARY_DIR}/singing.wav"
            VERBATIM)
        add_custom_target(visor_voice DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/singing.wav")
        add_dependencies(shot visor_voice)
        add_dependencies(shot_keys visor_voice)
    endif()
endif()
