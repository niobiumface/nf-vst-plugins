juce_add_plugin(Hydra
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Hydra}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Hdra
    FORMATS VST3 Standalone
    PRODUCT_NAME "Hydra"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Hydra PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Hydra PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Hydra
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy Hydra.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(Hydra)

# Dev tool: plays the real processor and renders the editor to PNG (tests/hydra_snapshot.cpp)
add_executable(hydra_snapshot ${CMAKE_SOURCE_DIR}/tests/hydra_snapshot.cpp)
target_link_libraries(hydra_snapshot PRIVATE Hydra)
target_include_directories(hydra_snapshot PRIVATE $<TARGET_PROPERTY:Hydra,INCLUDE_DIRECTORIES>)
target_compile_definitions(hydra_snapshot PRIVATE $<TARGET_PROPERTY:Hydra,COMPILE_DEFINITIONS>)
target_compile_features(hydra_snapshot PRIVATE cxx_std_20)
