# JUCE plugin target. AU is only produced on macOS; on Linux/Windows the
# same code builds as VST3 + Standalone so it can be developed and tested.

set(NSTH_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional; otherwise JUCE 8.0.4 is downloaded)")

if(NSTH_JUCE_DIR)
    add_subdirectory(${NSTH_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(NSTH_FORMATS AU VST3 Standalone)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
else()
    set(NSTH_FORMATS VST3 Standalone)
endif()

juce_add_plugin(NSTHarmonizer
    COMPANY_NAME "NST"
    BUNDLE_ID "com.nst.nstharmonizer"
    PLUGIN_MANUFACTURER_CODE Nstx
    PLUGIN_CODE Nsth
    PRODUCT_NAME "NSTHarmonizer"
    DESCRIPTION "Vocal harmonizer with per-voice pitch correction"
    FORMATS ${NSTH_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE          # MIDI mode / chord-from-MIDI
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    # 'aumf' = Music Effect: Logic lets you send a MIDI track to it via the
    # plugin's sidechain MIDI menu (top-right of the plugin window).
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    VST3_CATEGORIES Fx "Pitch Shift"
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(NSTHarmonizer)

target_sources(NSTHarmonizer PRIVATE
    Source/plugin/Parameters.cpp
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/LookAndFeel.cpp)

target_compile_definitions(NSTHarmonizer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(NSTHarmonizer
    PRIVATE
        nsth_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Host-side validation: loads the built VST3 like a DAW would.
if(NSTH_BUILD_TESTS AND NOT APPLE)
    juce_add_console_app(nsth_hosttest PRODUCT_NAME "nsth_hosttest")
    target_sources(nsth_hosttest PRIVATE tests/HostTest.cpp)
    juce_generate_juce_header(nsth_hosttest)
    target_compile_definitions(nsth_hosttest PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(nsth_hosttest PRIVATE
        juce::juce_audio_processors juce::juce_audio_utils juce::juce_gui_basics
        juce::juce_recommended_config_flags)
    add_dependencies(nsth_hosttest NSTHarmonizer_VST3)
endif()
