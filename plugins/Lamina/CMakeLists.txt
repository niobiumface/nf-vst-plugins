juce_add_plugin(Lamina
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Lamina}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Lmna
    FORMATS VST3 Standalone
    PRODUCT_NAME "LAMINA PL-1"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Lamina PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Lamina PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Lamina
    PRIVATE
        studioui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy LAMINA PL-1.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(Lamina)

# Dev tool: measurements (decay, density, nulls, UNMASK, CPU, sleep), presets, A/B WAVs (tests/lamina_snapshot.cpp)
add_executable(lamina_snapshot ${CMAKE_SOURCE_DIR}/tests/lamina_snapshot.cpp)
target_link_libraries(lamina_snapshot PRIVATE Lamina)
target_include_directories(lamina_snapshot PRIVATE $<TARGET_PROPERTY:Lamina,INCLUDE_DIRECTORIES>)
target_compile_definitions(lamina_snapshot PRIVATE $<TARGET_PROPERTY:Lamina,COMPILE_DEFINITIONS>)
target_compile_features(lamina_snapshot PRIVATE cxx_std_20)
