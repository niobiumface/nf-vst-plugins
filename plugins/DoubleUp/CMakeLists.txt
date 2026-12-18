# Double Up – built in this repository since it moved here from its own source tree (JUCE 8 -> JUCE 9).
# Static MSVC runtime like the published 1.0.0 (no VC++ redistributable needed); applies to targets in this directory.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(DOUBLEUP_AVX2 "AVX2" OFF)

juce_add_plugin(DoubleUp
    PLUGIN_NAME "DOUBLE UP"
    PRODUCT_NAME "DoubleUp"
    COMPANY_NAME "n-f.pro"
    BUNDLE_ID "pro.n-f.doubleup"
    PLUGIN_MANUFACTURER_CODE Nfpr
    PLUGIN_CODE Dbup
    VERSION "${NF_VERSION_DoubleUp}"
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Modulation "Pitch Shift" Stereo
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD}
)

nf_deploy_vst3(DoubleUp)

set(DOUBLEUP_ANIM_ASSETS "")
foreach(level 000 010 020 030 040 050 060 070 080 090 100)
    foreach(frame 0 1 2)
        list(APPEND DOUBLEUP_ANIM_ASSETS "anim/double_${level}_f${frame}.png")
    endforeach()
endforeach()

set(DOUBLEUP_FACTORY_ASSETS
    Source/presets/factory/factory_tight_rap_main.xml
    Source/presets/factory/factory_boom_bap_punch_in.xml
    Source/presets/factory/factory_wide_hook_stack.xml
    Source/presets/factory/factory_late_night_rnb.xml
    Source/presets/factory/factory_velvet_harmonies.xml
    Source/presets/factory/factory_adlib_throw.xml
    Source/presets/factory/factory_deep_oct_double.xml
    Source/presets/factory/factory_airy_whisper_stack.xml
    Source/presets/factory/factory_mono_thickener.xml
    Source/presets/factory/factory_cypher_chorus.xml
    Source/presets/factory/factory_send_bus_wet.xml
    Source/presets/factory/factory_signature_vocal.xml
)

juce_add_binary_data(DoubleUpAssets
    NAMESPACE DoubleUpData
    SOURCES
        ${DOUBLEUP_ANIM_ASSETS}
        ui/ui_frame.png
        ui/knob_main_strip.png
        ui/knob_small_strip.png
        ui/mode_rap.png
        ui/mode_rnb.png
        ui/bypass_off.png
        ui/bypass_on.png
        palette.json
        ${DOUBLEUP_FACTORY_ASSETS}
)

set(DOUBLEUP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/FractionalDelayLine.cpp
    Source/dsp/MicroPitchShifter.cpp
    Source/dsp/HumanizeLfo.cpp
    Source/dsp/OctaveGenerator.cpp
    Source/dsp/ToneTiltFilter.cpp
    Source/dsp/AirShelfDeEsser.cpp
    Source/dsp/RapRnbVoicing.cpp
    Source/dsp/VocalTestSynth.cpp
    Source/dsp/SafetyLimiter.cpp
    Source/dsp/DoubleUpEngine.cpp
    Source/ui/IndexedImage.cpp
    Source/ui/SpriteBank.cpp
    Source/ui/PixelScaler.cpp
    Source/ui/PixelFont.cpp
    Source/ui/KnobStrip.cpp
    Source/ui/BoothSceneComponent.cpp
    Source/ui/SpriteToggleButton.cpp
    Source/ui/ModeColorFx.cpp
    Source/ui/DoubleUpLookAndFeel.cpp
    Source/presets/PresetManager.cpp
)

target_sources(DoubleUp PRIVATE ${DOUBLEUP_SOURCES})

target_compile_definitions(DoubleUp
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_MODAL_LOOPS_PERMITTED=1
)

target_link_libraries(DoubleUp
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        DoubleUpAssets
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
    PUBLIC
        juce::juce_recommended_config_flags
)

function(doubleup_msvc_flags target)
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /utf-8 /MP /external:anglebrackets /external:W0>
        $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/O2 /fp:fast>
    )
    target_compile_definitions(${target} PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        _CRT_SECURE_NO_WARNINGS
    )
    if(DOUBLEUP_AVX2)
        target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/arch:AVX2>)
    endif()
endfunction()

doubleup_msvc_flags(DoubleUp)
target_include_directories(DoubleUp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Source")

juce_add_console_app(DoubleUpTests PRODUCT_NAME "DoubleUpTests")
target_sources(DoubleUpTests PRIVATE tests/DoubleUpTests.cpp ${DOUBLEUP_SOURCES})
target_include_directories(DoubleUpTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_link_libraries(DoubleUpTests PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    DoubleUpAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
doubleup_msvc_flags(DoubleUpTests)

juce_add_console_app(DoubleUpBench PRODUCT_NAME "DoubleUpBench")
target_sources(DoubleUpBench PRIVATE bench/DoubleUpBench.cpp ${DOUBLEUP_SOURCES})
target_include_directories(DoubleUpBench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_link_libraries(DoubleUpBench PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    DoubleUpAssets
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
doubleup_msvc_flags(DoubleUpBench)

enable_testing()
add_test(NAME DoubleUpTests COMMAND DoubleUpTests)
