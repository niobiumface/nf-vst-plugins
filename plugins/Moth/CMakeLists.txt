juce_add_plugin(Moth
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Moth}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Mthx
    FORMATS VST3 Standalone
    PRODUCT_NAME "Moth"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Modulation
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Moth PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Moth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Moth
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Dev tool: plays a guitar-ish loop through the real processor and renders the editor to PNG (tests/moth_snapshot.cpp)
add_executable(moth_snapshot ${CMAKE_SOURCE_DIR}/tests/moth_snapshot.cpp)
target_link_libraries(moth_snapshot PRIVATE Moth)
target_include_directories(moth_snapshot PRIVATE $<TARGET_PROPERTY:Moth,INCLUDE_DIRECTORIES>)
target_compile_definitions(moth_snapshot PRIVATE $<TARGET_PROPERTY:Moth,COMPILE_DEFINITIONS>)
target_compile_features(moth_snapshot PRIVATE cxx_std_20)

# Dev tool: renders the A/B demo (dry/wet WAV) through the real processor (tests/moth_render.cpp)
add_executable(moth_render ${CMAKE_SOURCE_DIR}/tests/moth_render.cpp)
target_link_libraries(moth_render PRIVATE Moth)
target_include_directories(moth_render PRIVATE $<TARGET_PROPERTY:Moth,INCLUDE_DIRECTORIES>)
target_compile_definitions(moth_render PRIVATE $<TARGET_PROPERTY:Moth,COMPILE_DEFINITIONS>)
target_compile_features(moth_render PRIVATE cxx_std_20)
