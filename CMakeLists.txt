cmake_minimum_required(VERSION 3.22)

project(VSTPlugins VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(PLUGINS_COPY_AFTER_BUILD "Copy built plugins into the system plugin folders (needs admin on Windows)" OFF)
option(PLUGINS_DEPLOY_VST3 "After every build, copy the plugins that call nf_deploy_vst3 into the usual VST3 folders" ON)

# Post-build copy of <target>'s .vst3 bundle into the common VST3 folders (system + per user). Never fails the build.
set(NF_VST3_DIRS "C:/Program Files/Common Files/VST3|$ENV{LOCALAPPDATA}/Programs/Common/VST3")
function(nf_deploy_vst3 target)
    if(NOT PLUGINS_DEPLOY_VST3 OR NOT WIN32)
        return()
    endif()
    get_target_property(bundle ${target}_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    get_filename_component(name "${bundle}" NAME)
    add_custom_command(TARGET ${target}_VST3 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" "-DSRC=${bundle}" "-DNAME=${name}" "-DDESTS=${NF_VST3_DIRS}"
                -P "${CMAKE_SOURCE_DIR}/cmake/DeployVst3.cmake"
        VERBATIM)
endfunction()

# Per-plugin versions: release/catalog.json is the only place they are set (NF_VERSION_<target>)
set(NF_CATALOG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/release/catalog.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NF_CATALOG_FILE}")
file(READ "${NF_CATALOG_FILE}" nf_catalog)
string(JSON nf_plugin_count LENGTH "${nf_catalog}" plugins)
math(EXPR nf_plugin_last "${nf_plugin_count} - 1")
foreach(nf_i RANGE ${nf_plugin_last})
    string(JSON nf_target GET "${nf_catalog}" plugins ${nf_i} target)
    string(JSON nf_version GET "${nf_catalog}" plugins ${nf_i} version)
    set(NF_VERSION_${nf_target} "${nf_version}")
endforeach()

add_subdirectory(libs/JUCE)

# Shared header-only libraries
add_library(pixelui INTERFACE)
target_include_directories(pixelui INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)

# Studio Series: photoreal 19" rack UI (shared/studioui, uses the n-f.pro splash from shared/brand)
add_library(studioui INTERFACE)
target_include_directories(studioui INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)

add_library(sharedsp INTERFACE)
target_include_directories(sharedsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/shared)

# DSP unit tests (no JUCE)
add_executable(dsp_test tests/dsp_test.cpp)
target_link_libraries(dsp_test PRIVATE sharedsp)

# Plugins
add_subdirectory(plugins/CUtTA)
add_subdirectory(plugins/Sub)
add_subdirectory(plugins/IronS)
add_subdirectory(plugins/Pyre)
add_subdirectory(plugins/Seance)
add_subdirectory(plugins/Rot)
add_subdirectory(plugins/Moth)
add_subdirectory(plugins/Obelisk)
add_subdirectory(plugins/Organum)
add_subdirectory(plugins/Omen)
add_subdirectory(plugins/Hydra)
add_subdirectory(plugins/Lich)

# Dark Series plugins with their own pixel UI code (moved here from their own source trees)
add_subdirectory(plugins/Boilin)
add_subdirectory(plugins/DoubleUp)
add_subdirectory(plugins/TrunkRattle)

# Blank Series (plain panel, no scene)
add_subdirectory(plugins/LofiMaker)

# Studio Series (photoreal rack units, effects only)
add_subdirectory(plugins/VMC1)
add_subdirectory(plugins/Kerf)

# n-f.pro Launcher (desktop app, docs/launcher-plan.md)
add_subdirectory(apps/Launcher)
