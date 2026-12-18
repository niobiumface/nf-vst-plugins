# Boilin' – built in this repository since it moved here from its own source tree (JUCE 8 -> JUCE 9).
# Static MSVC runtime like the published 1.0.0 (no VC++ redistributable needed); applies to targets in this directory.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(BOILIN_AVX2 "AVX2" OFF)
juce_add_plugin(Boilin
    COMPANY_NAME "n-f.pro"
    BUNDLE_ID "pro.n-f.boilin"
    PLUGIN_MANUFACTURER_CODE Nfpr
    PLUGIN_CODE Boil
    VERSION "${NF_VERSION_Boilin}"
    FORMATS VST3 Standalone
    PLUGIN_NAME "Boilin'"
    PRODUCT_NAME "Boilin"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Distortion Dynamics
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD}
)

nf_deploy_vst3(Boilin)

set(BOILIN_ASSET_SOURCES "")

foreach(level RANGE 0 10)
    math(EXPR percent "${level} * 10")
    if(percent LESS 10)
        set(tag "00${percent}")
    elseif(percent LESS 100)
        set(tag "0${percent}")
    else()
        set(tag "${percent}")
    endif()
    foreach(frame RANGE 0 2)
        set(asset "${CMAKE_CURRENT_SOURCE_DIR}/anim/heat_${tag}_f${frame}.png")
        if(NOT EXISTS "${asset}")
            message(FATAL_ERROR "Missing asset: ${asset}")
        endif()
        list(APPEND BOILIN_ASSET_SOURCES "${asset}")
    endforeach()
endforeach()

foreach(rel
    ui/ui_frame.png
    ui/knob_heat_strip.png
    ui/knob_color_strip.png
    ui/knob_small_strip.png
    ui/bypass_off.png
    ui/bypass_on.png
    palette.json
)
    set(asset "${CMAKE_CURRENT_SOURCE_DIR}/${rel}")
    if(NOT EXISTS "${asset}")
        message(FATAL_ERROR "Missing asset: ${asset}")
    endif()
    list(APPEND BOILIN_ASSET_SOURCES "${asset}")
endforeach()

foreach(preset
    cold_water.xml
    pilot_light.xml
    simmer.xml
    half_boil.xml
    rolling_boil.xml
    pasta_night.xml
    overcooked.xml
    kitchen_fire.xml
    steam_clean.xml
    grandmas_soup.xml
)
    set(asset "${CMAKE_CURRENT_SOURCE_DIR}/Source/presets/factory/${preset}")
    if(NOT EXISTS "${asset}")
        message(FATAL_ERROR "Missing factory preset: ${asset}")
    endif()
    list(APPEND BOILIN_ASSET_SOURCES "${asset}")
endforeach()

juce_add_binary_data(BoilinAssets
    NAMESPACE BoilinData
    SOURCES ${BOILIN_ASSET_SOURCES}
)

# Sources are attached after BOILIN_SOURCES is defined.

target_include_directories(Boilin PRIVATE Source)

target_compile_definitions(Boilin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=1
)

target_link_libraries(Boilin PRIVATE
    BoilinAssets
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

function(boilin_apply_warnings target)
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /utf-8 /MP>
        $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/O2 /fp:fast>
    )
    if(BOILIN_AVX2)
        target_compile_options(${target} PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/arch:AVX2>
        )
    endif()
endfunction()

boilin_apply_warnings(Boilin)

set(BOILIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/dsp/HeatDrive.cpp
    Source/dsp/GlueComp.cpp
    Source/dsp/ColorTilt.cpp
    Source/dsp/Clipper.cpp
    Source/dsp/BoilinEngine.cpp
    Source/ui/PaletteSwap.cpp
    Source/ui/SpriteBank.cpp
    Source/ui/PixelScaler.cpp
    Source/ui/PixelFont.cpp
    Source/ui/KnobStrip.cpp
    Source/ui/SceneComponent.cpp
    Source/ui/BypassSwitch.cpp
    Source/ui/BoilinLookAndFeel.cpp
    Source/presets/PresetManager.cpp
)

target_sources(Boilin PRIVATE ${BOILIN_SOURCES})

# Console targets are added once their sources exist (phases 2 and 3).
set(BOILIN_HAVE_TESTS OFF)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/BoilinTests.cpp")
    set(BOILIN_HAVE_TESTS ON)
endif()

enable_testing()

if(BOILIN_HAVE_TESTS)
    juce_add_console_app(BoilinTests PRODUCT_NAME BoilinTests)
    target_sources(BoilinTests PRIVATE
        tests/BoilinTests.cpp
        ${BOILIN_SOURCES}
    )
    target_include_directories(BoilinTests PRIVATE Source)
    target_compile_definitions(BoilinTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_MODAL_LOOPS_PERMITTED=1
    )
    target_link_libraries(BoilinTests PRIVATE
        BoilinAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
    boilin_apply_warnings(BoilinTests)
    add_test(NAME BoilinTests COMMAND BoilinTests)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bench/BoilinBench.cpp")
    juce_add_console_app(BoilinBench PRODUCT_NAME BoilinBench)
    target_sources(BoilinBench PRIVATE
        bench/BoilinBench.cpp
        ${BOILIN_SOURCES}
    )
    target_include_directories(BoilinBench PRIVATE Source)
    target_compile_definitions(BoilinBench PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_MODAL_LOOPS_PERMITTED=1
    )
    target_link_libraries(BoilinBench PRIVATE
        BoilinAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
    )
    boilin_apply_warnings(BoilinBench)
endif()
