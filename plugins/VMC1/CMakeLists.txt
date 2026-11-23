juce_add_plugin(VMC1
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_VMC1}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Vmc1
    FORMATS VST3 Standalone
    PRODUCT_NAME "VMC-1"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(VMC1 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(VMC1 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(VMC1
    PRIVATE
        studioui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy VMC-1.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(VMC1)

# Dev tool: renders the editor to PNG, measures the static curve / THD / aliasing / CPU, renders A/B WAVs
# (tests/vmc1_snapshot.cpp)
add_executable(vmc1_snapshot ${CMAKE_SOURCE_DIR}/tests/vmc1_snapshot.cpp)
target_link_libraries(vmc1_snapshot PRIVATE VMC1)
target_include_directories(vmc1_snapshot PRIVATE $<TARGET_PROPERTY:VMC1,INCLUDE_DIRECTORIES>)
target_compile_definitions(vmc1_snapshot PRIVATE $<TARGET_PROPERTY:VMC1,COMPILE_DEFINITIONS>)
target_compile_features(vmc1_snapshot PRIVATE cxx_std_20)
