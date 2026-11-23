juce_add_plugin(Rot
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Rot}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Rotc
    FORMATS VST3 Standalone
    PRODUCT_NAME "Rot"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Rot PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Rot PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Rot
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Dev tool: plays a drum + bass loop through the real processor and renders the editor to PNG (tests/rot_snapshot.cpp)
add_executable(rot_snapshot ${CMAKE_SOURCE_DIR}/tests/rot_snapshot.cpp)
target_link_libraries(rot_snapshot PRIVATE Rot)
target_include_directories(rot_snapshot PRIVATE $<TARGET_PROPERTY:Rot,INCLUDE_DIRECTORIES>)
target_compile_definitions(rot_snapshot PRIVATE $<TARGET_PROPERTY:Rot,COMPILE_DEFINITIONS>)
target_compile_features(rot_snapshot PRIVATE cxx_std_20)

# Dev tool: renders the A/B demo (dry/wet WAV) through the real processor (tests/rot_render.cpp)
add_executable(rot_render ${CMAKE_SOURCE_DIR}/tests/rot_render.cpp)
target_link_libraries(rot_render PRIVATE Rot)
target_include_directories(rot_render PRIVATE $<TARGET_PROPERTY:Rot,INCLUDE_DIRECTORIES>)
target_compile_definitions(rot_render PRIVATE $<TARGET_PROPERTY:Rot,COMPILE_DEFINITIONS>)
target_compile_features(rot_render PRIVATE cxx_std_20)
