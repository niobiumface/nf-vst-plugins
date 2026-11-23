juce_add_plugin(Obelisk
    COMPANY_NAME "n-f.pro"
    VERSION "${NF_VERSION_Obelisk}"
    PLUGIN_MANUFACTURER_CODE Glab
    PLUGIN_CODE Oblk
    FORMATS VST3 Standalone
    PRODUCT_NAME "Obelisk"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD})

target_sources(Obelisk PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Obelisk PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Obelisk
    PRIVATE
        pixelui
        sharedsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Dev tool: runs the real processor (drone) and renders the editor to PNG (tests/obelisk_snapshot.cpp)
add_executable(obelisk_snapshot ${CMAKE_SOURCE_DIR}/tests/obelisk_snapshot.cpp)
target_link_libraries(obelisk_snapshot PRIVATE Obelisk)
target_include_directories(obelisk_snapshot PRIVATE $<TARGET_PROPERTY:Obelisk,INCLUDE_DIRECTORIES>)
target_compile_definitions(obelisk_snapshot PRIVATE $<TARGET_PROPERTY:Obelisk,COMPILE_DEFINITIONS>)
target_compile_features(obelisk_snapshot PRIVATE cxx_std_20)
