juce_add_plugin(Omen
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Omen}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Omnx
    FORMATS VST3 Standalone
    PRODUCT_NAME "Omen"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Omen PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Omen PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Omen
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy Omen.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(Omen)

# Dev tool: runs the real processor (transition FX) and renders the editor to PNG (tests/omen_snapshot.cpp)
add_executable(omen_snapshot ${CMAKE_SOURCE_DIR}/tests/omen_snapshot.cpp)
target_link_libraries(omen_snapshot PRIVATE Omen)
target_include_directories(omen_snapshot PRIVATE $<TARGET_PROPERTY:Omen,INCLUDE_DIRECTORIES>)
target_compile_definitions(omen_snapshot PRIVATE $<TARGET_PROPERTY:Omen,COMPILE_DEFINITIONS>)
target_compile_features(omen_snapshot PRIVATE cxx_std_20)
