juce_add_plugin(Kerf
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Kerf}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Kerf
    FORMATS VST3 Standalone
    PRODUCT_NAME "KERF K-808"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Distortion Dynamics
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Kerf PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Kerf PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Kerf
    PRIVATE
        studioui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# copy KERF K-808.vst3 into the VST3 folders after every build (root CMakeLists: nf_deploy_vst3)
nf_deploy_vst3(Kerf)

# Dev tool: renders the faceplate to PNG, measures aliasing / nulls / latency / CPU, renders A/B WAVs
# (tests/kerf_snapshot.cpp)
add_executable(kerf_snapshot ${CMAKE_SOURCE_DIR}/tests/kerf_snapshot.cpp)
target_link_libraries(kerf_snapshot PRIVATE Kerf)
target_include_directories(kerf_snapshot PRIVATE $<TARGET_PROPERTY:Kerf,INCLUDE_DIRECTORIES>)
target_compile_definitions(kerf_snapshot PRIVATE $<TARGET_PROPERTY:Kerf,COMPILE_DEFINITIONS>)
target_compile_features(kerf_snapshot PRIVATE cxx_std_20)
