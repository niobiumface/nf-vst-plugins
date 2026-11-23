juce_add_plugin(Organum
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Organum}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Orgm
    FORMATS VST3 Standalone
    PRODUCT_NAME "Organum"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Organum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Organum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Organum
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Dev tool: plays chords through the real processor and renders the editor to PNG (tests/organum_snapshot.cpp)
add_executable(organum_snapshot ${CMAKE_SOURCE_DIR}/tests/organum_snapshot.cpp)
target_link_libraries(organum_snapshot PRIVATE Organum)
target_include_directories(organum_snapshot PRIVATE $<TARGET_PROPERTY:Organum,INCLUDE_DIRECTORIES>)
target_compile_definitions(organum_snapshot PRIVATE $<TARGET_PROPERTY:Organum,COMPILE_DEFINITIONS>)
target_compile_features(organum_snapshot PRIVATE cxx_std_20)
