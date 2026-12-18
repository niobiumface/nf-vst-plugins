# LOFI Maker Pro (target LofiMaker) – the first n-f.pro plugin, Blank Series. Built in this repository since it moved
# here from its own source tree. Plugin codes, company name and product name stay as published, so hosts keep
# recognising existing installs and sessions.
juce_add_plugin(LofiMaker
    COMPANY_NAME "LofiStudio"
    VERSION "${NF_VERSION_LofiMaker}"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${PLUGINS_COPY_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE LFMK
    PLUGIN_CODE LF01
    FORMATS VST3 Standalone
    PRODUCT_NAME "LofiMaker"
    VST3_CATEGORIES "Fx|Filter|Distortion"
    VST3_AUTO_MANIFEST TRUE
)

nf_deploy_vst3(LofiMaker)

juce_generate_juce_header(LofiMaker)

target_sources(LofiMaker PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(LofiMaker PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(LofiMaker
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
