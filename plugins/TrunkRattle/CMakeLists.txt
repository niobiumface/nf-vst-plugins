# Trunk Rattle – built in this repository since it moved here from its own source tree (JUCE 8 -> JUCE 9).
# Static MSVC runtime like the published 1.0.0 (no VC++ redistributable needed); applies to targets in this directory.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(TRUNKRATTLE_AVX2 "AVX2" OFF)

juce_add_plugin(TrunkRattle
    COMPANY_NAME "n-f.pro"
    BUNDLE_ID "pro.n-f.trunkrattle"
    VERSION "${NF_VERSION_TrunkRattle}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE Nfpr
    PLUGIN_CODE Trkl
    FORMATS VST3 Standalone
    PRODUCT_NAME "TrunkRattle"
    PLUGIN_NAME "Trunk Rattle"
    VST3_CATEGORIES Instrument Synth Drum)

nf_deploy_vst3(TrunkRattle)

set(TR_ANIM_SOURCES "")
foreach(step 000 010 020 030 040 050 060 070 080 090 100)
    foreach(fr 0 1 2)
        list(APPEND TR_ANIM_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/anim/rattle_${step}_f${fr}.png")
    endforeach()
endforeach()

set(TR_FACTORY_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/crenshaw_sub.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/hydraulics_bounce.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/clipped_trunk.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/short_spinz.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/long_glide_808.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/rattle_hum.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/clean_compton.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/blown_speaker.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/sub_woofer_test.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/warm_tape_808.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/drill_slide.xml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/fifteen_inch_slam.xml")

juce_add_binary_data(TrunkRattleAssets
    NAMESPACE TrunkRattleData
    SOURCES
        ${TR_ANIM_SOURCES}
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/ui_frame.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/knob_gold_strip.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/knob_small_strip.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/sub_off.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/sub_on.png"
        "${CMAKE_CURRENT_SOURCE_DIR}/palette.json"
        ${TR_FACTORY_SOURCES})

set(TR_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/Oscillator808.cpp
    Source/dsp/PitchEnvelope.cpp
    Source/dsp/AmpEnvelope.cpp
    Source/dsp/GlideProcessor.cpp
    Source/dsp/SubLayer.cpp
    Source/dsp/WarmthStage.cpp
    Source/dsp/DriveStage.cpp
    Source/dsp/ToneFilter.cpp
    Source/dsp/PunchCompressor.cpp
    Source/dsp/SafetyLimiter.cpp
    Source/dsp/TrunkRattleSynth.cpp
    Source/ui/IndexedImage.cpp
    Source/ui/SpriteBank.cpp
    Source/ui/PixelScaler.cpp
    Source/ui/PixelFont.cpp
    Source/ui/KnobStrip.cpp
    Source/ui/TrunkSceneComponent.cpp
    Source/ui/SubSwitchButton.cpp
    Source/ui/WarmthFx.cpp
    Source/ui/TrunkLookAndFeel.cpp
    Source/presets/PresetManager.cpp)

target_sources(TrunkRattle PRIVATE ${TR_SOURCES})

target_include_directories(TrunkRattle PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

target_compile_definitions(TrunkRattle PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(TrunkRattle PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    TrunkRattleAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

function(tr_apply_warnings target)
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /utf-8 /MP /external:anglebrackets /external:W0>
        $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/O2 /fp:fast>)
    if(TRUNKRATTLE_AVX2)
        target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/arch:AVX2>)
    endif()
endfunction()

tr_apply_warnings(TrunkRattle)

juce_add_console_app(TrunkRattleTests PRODUCT_NAME TrunkRattleTests)
target_sources(TrunkRattleTests PRIVATE ${TR_SOURCES} tests/TrunkRattleTests.cpp)
target_include_directories(TrunkRattleTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_compile_definitions(TrunkRattleTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(TrunkRattleTests PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    TrunkRattleAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
tr_apply_warnings(TrunkRattleTests)

juce_add_console_app(TrunkRattleBench PRODUCT_NAME TrunkRattleBench)
target_sources(TrunkRattleBench PRIVATE ${TR_SOURCES} bench/TrunkRattleBench.cpp)
target_include_directories(TrunkRattleBench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_compile_definitions(TrunkRattleBench PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(TrunkRattleBench PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    TrunkRattleAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
tr_apply_warnings(TrunkRattleBench)

enable_testing()
add_test(NAME TrunkRattleTests COMMAND TrunkRattleTests)
