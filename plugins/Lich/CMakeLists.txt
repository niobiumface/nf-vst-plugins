juce_add_plugin(Lich
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Lich}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Lich
    FORMATS VST3 Standalone
    PRODUCT_NAME "Lich"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Lich PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Lich PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Lich
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy Lich.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(Lich)

# Dev tool: plays the real processor and renders the editor to PNG (tests/lich_snapshot.cpp)
add_executable(lich_snapshot ${CMAKE_SOURCE_DIR}/tests/lich_snapshot.cpp)
target_link_libraries(lich_snapshot PRIVATE Lich)
target_include_directories(lich_snapshot PRIVATE $<TARGET_PROPERTY:Lich,INCLUDE_DIRECTORIES>)
target_compile_definitions(lich_snapshot PRIVATE $<TARGET_PROPERTY:Lich,COMPILE_DEFINITIONS>)
target_compile_features(lich_snapshot PRIVATE cxx_std_20)
