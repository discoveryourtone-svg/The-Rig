cmake_minimum_required(VERSION 3.22)

project(TheRig VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

# Use a local JUCE checkout if present, otherwise download it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif(DEFINED RIG_JUCE_DIR)
    add_subdirectory(${RIG_JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ── Artwork, fonts and cab captures ─────────────────────────────────────────
# Each pedal keeps its own resources under its own namespace, so nothing clashes.
set(B Resources/blocks)
juce_add_binary_data(SculptorAssets  HEADER_NAME SculptorAssets.h  NAMESPACE SculptorAssets  SOURCES
    ${B}/sculptor/Jost-400.ttf ${B}/sculptor/Jost-600.ttf ${B}/sculptor/art/sprites.json ${B}/sculptor/art/face_bg.png)
juce_add_binary_data(EngineAssets    HEADER_NAME EngineAssets.h    NAMESPACE EngineAssets    SOURCES
    ${B}/engine/Jost-400.ttf ${B}/engine/Jost-600.ttf)
file(GLOB PH_UI CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${B}/powerhouse/ui/*.png" "${CMAKE_CURRENT_SOURCE_DIR}/${B}/powerhouse/ui/*.jpg")
juce_add_binary_data(PowerhouseAssets HEADER_NAME PowerhouseAssets.h NAMESPACE PowerhouseAssets SOURCES ${PH_UI})
file(GLOB CAB_IRS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${B}/cabinet/IRs/cab_*.wav")
juce_add_binary_data(CabinetAssets   HEADER_NAME CabinetAssets.h   NAMESPACE CabinetAssets   SOURCES
    ${B}/cabinet/Jost-400.ttf ${B}/cabinet/Jost-600.ttf ${CAB_IRS})
juce_add_binary_data(HypnotistAssets HEADER_NAME HypnotistAssets.h NAMESPACE HypnotistAssets SOURCES
    ${B}/hypnotist/Jost-400.ttf ${B}/hypnotist/Jost-600.ttf ${B}/hypnotist/art/sprites.json ${B}/hypnotist/art/face_bg.png
    ${B}/hypnotist/art/window.png ${B}/hypnotist/art/ptr-DEPTH.png ${B}/hypnotist/art/ptr-MODE.png ${B}/hypnotist/art/ptr-SPEED.png
    ${B}/hypnotist/art/fsCap.png ${B}/hypnotist/art/disc_dim.png ${B}/hypnotist/art/disc_lit.png)
juce_add_binary_data(AlchemistAssets HEADER_NAME AlchemistAssets.h NAMESPACE AlchemistAssets SOURCES
    ${B}/alchemist/Jost-400.ttf ${B}/alchemist/Jost-600.ttf ${B}/alchemist/art/pedal_bg.png ${B}/alchemist/art/ptr-TIME.png
    ${B}/alchemist/art/ptr-SPACE.png ${B}/alchemist/art/toggle-lever.png ${B}/alchemist/art/needle.png ${B}/alchemist/art/fs-ON.png)
file(GLOB GEAR_ART CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/rig/gear/*.png")
juce_add_binary_data(RigAssets       HEADER_NAME RigAssets.h       NAMESPACE RigAssets       SOURCES
    Resources/rig/Jost-400.ttf Resources/rig/Jost-600.ttf
    Resources/rig/pedal_sculptor.png Resources/rig/pedal_engine.png Resources/rig/pedal_hypnotist.png Resources/rig/pedal_alchemist.png
    Resources/rig/amp_head.png Resources/rig/cab_2x12.png Resources/rig/cab_4x12.png Resources/rig/ph_surround.png ${GEAR_ART})

set(RIG_ASSETS SculptorAssets EngineAssets PowerhouseAssets CabinetAssets HypnotistAssets AlchemistAssets RigAssets)

set(RIG_SOURCES
    Source/rig/RigProcessor.cpp
    Source/rig/RigEditor.cpp
    Source/rig/Gear.cpp
    Source/wrap/WrapSculptor.cpp
    Source/wrap/WrapEngine.cpp
    Source/wrap/WrapPowerhouse.cpp
    Source/wrap/WrapCabinet.cpp
    Source/wrap/WrapHypnotist.cpp
    Source/wrap/WrapAlchemist.cpp
    Source/blocks/ThirdParty/monocypher/monocypher.c
    Source/blocks/ThirdParty/monocypher/monocypher-ed25519.c)

set_source_files_properties(
    Source/blocks/ThirdParty/monocypher/monocypher.c
    Source/blocks/ThirdParty/monocypher/monocypher-ed25519.c
    PROPERTIES COMPILE_OPTIONS "$<$<C_COMPILER_ID:MSVC>:/W0>;$<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>")

set(RIG_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND RIG_FORMATS AU)
endif()

juce_add_plugin(TheRig
    COMPANY_NAME "Discover Your Tone"
    COMPANY_WEBSITE "https://discoveryourtone.com"
    BUNDLE_ID com.discoveryourtone.therig
    PLUGIN_MANUFACTURER_CODE Dytn
    PLUGIN_CODE DRig
    PRODUCT_NAME "The Rig"
    DESCRIPTION "Four pedals, The Powerhouse and The Cabinet in one plain-English rig."
    FORMATS ${RIG_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    # The standalone app opens the audio input (your guitar). macOS kills an app
    # that does this without a microphone permission string, so it bounces and quits.
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "The Rig listens to your guitar through the audio input."
    VST3_CATEGORIES Fx Amp
    AU_MAIN_TYPE kAudioUnitType_Effect
    ICON_BIG Resources/blocks/engine/AppIcon.png
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(TheRig PRIVATE ${RIG_SOURCES})

set(RIG_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_compile_definitions(TheRig PUBLIC ${RIG_DEFS})
target_link_libraries(TheRig
    PRIVATE ${RIG_ASSETS} juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Offline checks. RigRender renders every page to PNG and tries every control.
# RigChecks tests the sound: clicks, memory, sample rates, saving. It needs no screen.
option(RIG_BUILD_TESTS "Build the offline check tools" OFF)
if(RIG_BUILD_TESTS)
    foreach(tool RigRender RigChecks)
        juce_add_console_app(${tool} PRODUCT_NAME "${tool}")
        target_compile_definitions(${tool} PRIVATE ${RIG_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1
            JucePlugin_Name="The Rig" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0 JucePlugin_ProducesMidiOutput=0
            JucePlugin_IsMidiEffect=0 JucePlugin_VersionString="0.1.0" JucePlugin_Manufacturer="Discover Your Tone"
            JucePlugin_ManufacturerWebsite="https://discoveryourtone.com" JucePlugin_Desc="The Rig" JucePlugin_Version=0x00010000
            JucePlugin_EditorRequiresKeyboardFocus=0)
        target_link_libraries(${tool} PRIVATE ${RIG_ASSETS} juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    endforeach()
    target_sources(RigRender PRIVATE Tests/RenderMain.cpp ${RIG_SOURCES})
    target_sources(RigChecks PRIVATE Tests/ChecksMain.cpp ${RIG_SOURCES})
endif()
