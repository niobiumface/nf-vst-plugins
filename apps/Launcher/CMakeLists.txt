juce_add_gui_app(NFLauncher
    PRODUCT_NAME "n-f.pro Launcher"
    COMPANY_NAME "n-f.pro"
    VERSION "0.1.0")

# Assets/*.png are real editor renders from the <name>_snapshot tools
file(GLOB nf_launcher_assets CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png)
juce_add_binary_data(NFLauncherData SOURCES ${CMAKE_SOURCE_DIR}/release/catalog.json ${nf_launcher_assets})

target_sources(NFLauncher PRIVATE Source/Main.cpp)

target_compile_definitions(NFLauncher PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:NFLauncher,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:NFLauncher,JUCE_VERSION>")

target_link_libraries(NFLauncher
    PRIVATE
        pixelui
        NFLauncherData
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
