# Curve FX: Curve's built-in effects as AU and VST3 plug-ins for other hosts.
#
# A project of its own, so Curve's build is unchanged. The effects are compiled from where
# they are in Source/, not copied, so the plug-ins always match Curve. Build with
# scripts/build-curve-fx.sh.
#
# Once a plug-in has shipped, its AU subtype, bundle ID and the effect's parameter IDs and
# saved state are fixed: hosts' saved projects depend on them.

cmake_minimum_required(VERSION 3.22)

set(CURVE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# Curve's version, so the plug-ins are versioned with the app
file(STRINGS "${CURVE_ROOT}/CMakeLists.txt" curve_project_line REGEX "^project\\(Curve VERSION")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" CURVE_VERSION "${curve_project_line}")

project(CurveFX VERSION ${CURVE_VERSION})

set(CMAKE_OSX_DEPLOYMENT_TARGET "14.2" CACHE STRING "Minimum macOS version" FORCE)
set(CMAKE_OSX_SYSROOT "macosx" CACHE STRING "Use the latest installed macOS SDK")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")

add_compile_definitions(MAC_OS_X_VERSION_MIN_REQUIRED=140200)
add_compile_options(-Wno-deprecated-declarations)

set(CURVE_FX_FORMATS "AU;VST3" CACHE STRING "Plug-in formats to build")

add_subdirectory("${CURVE_ROOT}/JUCE" "${CMAKE_BINARY_DIR}/JUCE")

set(CURVE_FX_MANUFACTURER_CODE "Crve")
set(CURVE_FX_TARGETS "")

#==============================================================================
# curve_fx(<name> <class> <AU subtype> CATEGORY <VST3 category> SOURCES <files...>)
#
# <name> makes the plug-in "Curve <name>"; <class> is the effect's node, declared in
# Source/Plugins/<class>.h; SOURCES are relative to Source/Plugins.
function(curve_fx name class subtype)
    cmake_parse_arguments(FX "" "CATEGORY" "SOURCES" ${ARGN})

    set(target "CurveFX_${name}")
    string(TOLOWER "${name}" lower_name)

    juce_add_plugin(${target}
        PRODUCT_NAME                "Curve ${name}"
        PLUGIN_NAME                 "Curve ${name}"
        COMPANY_NAME                "Curve FX"
        BUNDLE_ID                   "com.thomasderham.curvefx.${lower_name}"
        VERSION                     ${CURVE_VERSION}
        FORMATS                     ${CURVE_FX_FORMATS}
        PLUGIN_MANUFACTURER_CODE    ${CURVE_FX_MANUFACTURER_CODE}
        PLUGIN_CODE                 ${subtype}
        AU_MAIN_TYPE                kAudioUnitType_Effect
        VST3_CATEGORIES             Fx ${FX_CATEGORY}
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    juce_generate_juce_header(${target})

    list(TRANSFORM FX_SOURCES PREPEND "${CURVE_ROOT}/Source/Plugins/")
    target_sources(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/CurveFxPlugin.cpp"
        ${FX_SOURCES})

    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CURVE_ROOT}/Source"
        "${CURVE_ROOT}/Source/Plugins")

    target_compile_definitions(${target} PRIVATE
        CURVE_FX_NODE_CLASS=${class}
        CURVE_FX_NODE_HEADER="${class}.h"
        JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)

    target_link_libraries(${target} PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

    set(CURVE_FX_TARGETS ${CURVE_FX_TARGETS} ${target} PARENT_SCOPE)
endfunction()

#==============================================================================
# The effects. AU subtypes must be unique and never change once shipped.

curve_fx(Reverb ReverbNode Crvb
    CATEGORY Reverb
    SOURCES  ReverbNode.cpp)

curve_fx(Pitch PitchNode Cpit
    CATEGORY "Pitch Shift"
    SOURCES  PitchNode.cpp PitchEditor.cpp)

#==============================================================================
# One target that builds every plug-in in every format
set(all_formats "")
foreach(target IN LISTS CURVE_FX_TARGETS)
    foreach(format IN LISTS CURVE_FX_FORMATS)
        list(APPEND all_formats ${target}_${format})
    endforeach()
endforeach()

add_custom_target(CurveFX_All DEPENDS ${all_formats})

#==============================================================================
# A tool, not built by default: draws every Curve effect's window to a PNG, to check their
# layouts, or with --text-fit checks that their text fits (see tests/editor-text-fit).
# cmake --build build-fx --target CurveFX_Snapshots
set(snapshot_effects ABSwitch Clipper Compressor Crossfeed Delay DigitalDelay Granular EnvelopeFilter Exciter Gain
    GraphicEq GuitarAmp BassAmp IRLoader IRCapture NamCapture MatrixConvolver Modulation NoiseGate Pan Phaser Pitch Resonator Reverb Rotary DeEsser Saturation SpeakerEmulation
    StereoUtility TapeEcho Tremolo Volume Widener Looper NamLoader Tuner)
set(snapshot_sources "")
foreach(effect IN LISTS snapshot_effects)
    list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/${effect}Node.cpp")
    if(EXISTS "${CURVE_ROOT}/Source/Plugins/${effect}Editor.cpp")
        list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/${effect}Editor.cpp")
    endif()
endforeach()

list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/NamCapture.cpp")

# The NAM Loader's engine, as Curve's CMakeLists.txt builds it
file(GLOB nam_sources CONFIGURE_DEPENDS
    "${CURVE_ROOT}/third_party/NeuralAmpModelerCore/NAM/*.cpp"
    "${CURVE_ROOT}/third_party/NeuralAmpModelerCore/NAM/wavenet/*.cpp")
add_library(CurveFX_Nam OBJECT EXCLUDE_FROM_ALL ${nam_sources} "${CURVE_ROOT}/Source/Plugins/NamModel.cpp")
target_include_directories(CurveFX_Nam SYSTEM PRIVATE
    "${CURVE_ROOT}/third_party/NeuralAmpModelerCore"
    "${CURVE_ROOT}/third_party/NeuralAmpModelerCore/Dependencies/eigen"
    "${CURVE_ROOT}/third_party/NeuralAmpModelerCore/Dependencies/nlohmann"
    "${CURVE_ROOT}/third_party/AudioDSPTools")
target_compile_features(CurveFX_Nam PRIVATE cxx_std_20)
target_compile_definitions(CurveFX_Nam PRIVATE NAM_ENABLE_A2_FAST)
target_compile_options(CurveFX_Nam PRIVATE -w)

juce_add_console_app(CurveFX_Snapshots PRODUCT_NAME "CurveFX_Snapshots")
set_target_properties(CurveFX_Snapshots PROPERTIES EXCLUDE_FROM_ALL TRUE)
juce_generate_juce_header(CurveFX_Snapshots)
target_sources(CurveFX_Snapshots PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/snapshots/Snapshots.cpp" ${snapshot_sources})
target_include_directories(CurveFX_Snapshots PRIVATE "${CURVE_ROOT}/Source" "${CURVE_ROOT}/Source/Plugins")
target_compile_definitions(CurveFX_Snapshots PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)
target_link_libraries(CurveFX_Snapshots PRIVATE
    CurveFX_Nam
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
