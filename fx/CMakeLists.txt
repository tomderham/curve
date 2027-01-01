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
# curve_fx(<name> <class> <AU subtype>
#     CATEGORY <VST3 category>
#     HELP <page>#<section>             its section of the online guide
#     [HEADER <file>]                   if the class isn't declared in <class>.h
#     [SOURCES <files...>]              besides <header's name>.cpp, and its ...Editor.cpp if there is one
#     [NOT_AUTOMATED <parameter IDs>]   lists that may grow, e.g. of models (see below)
#     [AUTOMATED <parameter IDs>]       that Curve itself keeps to MIDI Learn, e.g. a looper's buttons
#     [BUTTONS <parameter IDs>]         that go back off by themselves
#     [MIDI]                            takes MIDI too
#     [LIBRARIES <...>]
#     [RESOURCES <file or folder|folder in Contents/Resources ...>])
#
# <name> makes the plug-in "Curve <name>"; <class> is the effect's node. Files are in Source/Plugins,
# resources relative to the repository.
#
# A choice's place in its list is what a VST3 host records as automation, as a fraction of the list's
# length, so a list that grows would move what's recorded to other entries. Those that may grow aren't
# automated. Saved projects aren't affected: there an entry is saved by its name or number, so new ones
# must go at the end. A parameter added after a plug-in has shipped needs a higher versionHint.
function(curve_fx name class subtype)
    cmake_parse_arguments(FX "MIDI" "CATEGORY;HELP;HEADER" "SOURCES;NOT_AUTOMATED;AUTOMATED;BUTTONS;LIBRARIES;RESOURCES" ${ARGN})

    string(REGEX REPLACE "[^A-Za-z0-9]" "" short_name "${name}")
    string(TOLOWER "${short_name}" lower_name)
    set(target "CurveFX_${short_name}")

    if(NOT FX_HEADER)
        set(FX_HEADER "${class}.h")
    endif()

    set(wants_midi FALSE)
    if(FX_MIDI)
        set(wants_midi TRUE)
    endif()

    # An audio effect even if it takes MIDI: as a music effect, Logic wouldn't offer it on audio tracks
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
        NEEDS_MIDI_INPUT            ${wants_midi}
        NEEDS_MIDI_OUTPUT           FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    juce_generate_juce_header(${target})

    string(REGEX REPLACE "Node\\.h$" "" base "${FX_HEADER}")
    set(sources "${base}Node.cpp" ${FX_SOURCES})
    if(EXISTS "${CURVE_ROOT}/Source/Plugins/${base}Editor.cpp")
        list(APPEND sources "${base}Editor.cpp")
    endif()
    list(TRANSFORM sources PREPEND "${CURVE_ROOT}/Source/Plugins/")

    target_sources(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/CurveFxPlugin.cpp" ${sources})

    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CURVE_ROOT}/Source"
        "${CURVE_ROOT}/Source/Plugins")

    list(JOIN FX_NOT_AUTOMATED "," not_automated)
    list(JOIN FX_AUTOMATED "," automated)

    target_compile_definitions(${target} PRIVATE
        CURVE_FX=1
        CURVE_FX_NODE_CLASS=${class}
        CURVE_FX_NODE_HEADER="${FX_HEADER}"
        CURVE_FX_NOT_AUTOMATED="${not_automated}"
        JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
        JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)

    if(FX_AUTOMATED)
        target_compile_definitions(${target} PRIVATE CURVE_FX_AUTOMATED="${automated}")
    endif()

    if(FX_BUTTONS)
        list(JOIN FX_BUTTONS "," buttons)
        target_compile_definitions(${target} PRIVATE CURVE_FX_BUTTONS="${buttons}")
    endif()

    # In the source rather than on the command line, where the # would need care
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${target}_help/CurveFxHelp.h"
        CONTENT "#define CURVE_FX_HELP_URL \"${CURVE_FX_GUIDE}${FX_HELP}\"\n")
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${target}_help")

    target_link_libraries(${target} PRIVATE
        ${FX_LIBRARIES}
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

    foreach(format IN LISTS CURVE_FX_FORMATS)
        foreach(entry IN LISTS FX_RESOURCES ITEMS "Source/Assets/ThirdPartyNotices.txt|.")
            string(REPLACE "|" ";" entry "${entry}")
            list(GET entry 0 resource)
            list(GET entry 1 resource_folder)
            get_filename_component(resource_name "${resource}" NAME)
            set(copy copy_if_different)
            if(IS_DIRECTORY "${CURVE_ROOT}/${resource}")
                set(copy copy_directory)
            endif()
            set(into "$<TARGET_BUNDLE_CONTENT_DIR:${target}_${format}>/Resources/${resource_folder}")
            add_custom_command(TARGET ${target}_${format} PRE_LINK
                COMMAND ${CMAKE_COMMAND} -E make_directory "${into}"
                COMMAND ${CMAKE_COMMAND} -E ${copy} "${CURVE_ROOT}/${resource}" "${into}/${resource_name}"
                VERBATIM)
        endforeach()
    endforeach()

    set(CURVE_FX_TARGETS ${CURVE_FX_TARGETS} ${target} PARENT_SCOPE)
endfunction()

#==============================================================================
# The plug-ins. Names, AU subtypes, bundle IDs and parameter IDs never change once shipped, and the
# AU subtypes must be unique.
set(CURVE_FX_GUIDE "https://tomderham.github.io/curve/help/")

# Amps and cabinets
curve_fx("Guitar Amp" GuitarAmpNode Cgam CATEGORY Distortion HELP "amps-and-cabinets.html#guitar-amp"
    NOT_AUTOMATED model circuit circuit80)
curve_fx("Bass Amp" BassAmpNode Cbam CATEGORY Distortion HELP "amps-and-cabinets.html#bass-amp"
    NOT_AUTOMATED model)
curve_fx("IR Loader" IRLoaderNode Cirl CATEGORY Reverb HELP "amps-and-cabinets.html#ir-loader"
    BUTTONS nextIr previousIr)

# Drive and tone
curve_fx(Drive DriveNode Cdrv HEADER SaturationNode.h CATEGORY Distortion HELP "drive-and-saturation.html#drive"
    NOT_AUTOMATED model overdriveCircuit distortionCircuit fuzzCircuit boostCircuit)
curve_fx(Saturation SaturationNode Csat CATEGORY Distortion HELP "drive-and-saturation.html#saturation"
    NOT_AUTOMATED model)
curve_fx(Exciter ExciterNode Cexc CATEGORY EQ HELP "eq-and-dynamics.html#exciter")
curve_fx("Graphic EQ" GraphicEqNode Cgeq CATEGORY EQ HELP "eq-and-dynamics.html#graphic-eq"
    NOT_AUTOMATED model)

# Dynamics
curve_fx(Compressor CompressorNode Ccmp CATEGORY Dynamics HELP "eq-and-dynamics.html#compressor"
    NOT_AUTOMATED model)
curve_fx("De-Esser" DeEsserNode Cdes CATEGORY Dynamics HELP "eq-and-dynamics.html#de-esser")
curve_fx("Noise Gate" NoiseGateNode Cngt CATEGORY Dynamics HELP "eq-and-dynamics.html#noise-gate"
    NOT_AUTOMATED model)

# Modulation and filters
curve_fx("BBD Modulation" ModulationNode Cbbd CATEGORY Modulation HELP "modulation-and-filters.html#bbd-modulation"
    NOT_AUTOMATED model)
curve_fx(Phaser PhaserNode Cphs CATEGORY Modulation HELP "modulation-and-filters.html#phaser"
    NOT_AUTOMATED model)
curve_fx(Tremolo TremoloNode Ctrm CATEGORY Modulation HELP "modulation-and-filters.html#tremolo"
    NOT_AUTOMATED model)
curve_fx(Rotary RotaryNode Crot CATEGORY Modulation HELP "modulation-and-filters.html#rotary"
    NOT_AUTOMATED model)
curve_fx("Envelope Filter" EnvelopeFilterNode Cenv CATEGORY Filter HELP "modulation-and-filters.html#envelope-filter"
    NOT_AUTOMATED model)

# Delay and reverb
curve_fx("Digital Delay" DigitalDelayNode Cddl CATEGORY Delay HELP "delay-and-reverb.html#digital-delay"
    NOT_AUTOMATED model)
curve_fx("Tape Echo" TapeEchoNode Ctpe CATEGORY Delay HELP "delay-and-reverb.html#tape-echo"
    NOT_AUTOMATED model)
curve_fx(Granular GranularNode Cgrn CATEGORY Delay HELP "delay-and-reverb.html#granular"
    NOT_AUTOMATED mode)
curve_fx(Reverb ReverbNode Crvb CATEGORY Reverb HELP "delay-and-reverb.html#reverb"
    NOT_AUTOMATED character)

# Pitch and stereo
curve_fx(Pitch PitchNode Cpit CATEGORY "Pitch Shift" HELP "tuning-and-pitch.html#pitch"
    NOT_AUTOMATED model)
curve_fx(Resonator ResonatorNode Cres CATEGORY Filter HELP "tuning-and-pitch.html#resonator")
curve_fx(Widener WidenerNode Cwid CATEGORY Spatial HELP "stereo.html#widener"
    NOT_AUTOMATED model)
curve_fx("Headphone Speaker Emulation" SpeakerEmulationNode Cspk CATEGORY Spatial HELP "eq-and-autoeq.html#headphone-speaker-emulation"
    NOT_AUTOMATED model)

# Chords and loops
set(chord_model
    "third_party/chord-model/ChordsNeuralEngine.mlmodelc|ChordModel"
    "third_party/chord-model/ChordsCpu.mlmodelc|ChordModel")
curve_fx(Chords ChordsNode Cchd CATEGORY Analyzer HELP "tuning-and-pitch.html#chords"
    SOURCES      ChordListener.cpp ChordModel.mm
    LIBRARIES    "-framework CoreML"
    RESOURCES    ${chord_model})
curve_fx("Harmony Ideas" HarmonyIdeasNode Chrm MIDI CATEGORY Tools HELP "tuning-and-pitch.html#harmony-ideas"
    NOT_AUTOMATED genre
    SOURCES      ChordListener.cpp ChordModel.mm
    LIBRARIES    "-framework CoreML"
    RESOURCES    ${chord_model} "Source/Assets/HarmonyIdeas.txt|Assets")
curve_fx(Looper LooperNode Clop CATEGORY Delay HELP "loops.html#looper"
    AUTOMATED loop stop undo clear playOnce reverse halfSpeed
    BUTTONS loop stop undo clear playOnce)

#==============================================================================
# One target that builds every plug-in in every format
set(all_formats "")
foreach(target IN LISTS CURVE_FX_TARGETS)
    foreach(format IN LISTS CURVE_FX_FORMATS)
        list(APPEND all_formats ${target}_${format})
    endforeach()
endforeach()

add_custom_target(CurveFX_All DEPENDS ${all_formats})

# Those asked for, as one target: make builds several given to it one after another
set(CURVE_FX_SELECTED "" CACHE STRING "The targets CurveFX_Selected builds")
add_custom_target(CurveFX_Selected DEPENDS ${CURVE_FX_SELECTED})

#==============================================================================
# A tool, not built by default: draws every Curve effect's window to a PNG, to check their
# layouts, or with --text-fit checks that their text fits (see tests/editor-text-fit).
# cmake --build build-fx --target CurveFX_Snapshots
set(snapshot_effects ABSwitch Clipper Compressor Crossfeed Delay DigitalDelay Granular EnvelopeFilter Exciter Gain
    GraphicEq GuitarAmp BassAmp IRLoader IRCapture NamCapture MatrixConvolver Modulation NoiseGate Pan Phaser Pitch Resonator Reverb Rotary DeEsser Saturation SpeakerEmulation
    StereoUtility TapeEcho Tremolo Volume Widener Looper NamLoader Tuner Chords HarmonyIdeas)
set(snapshot_sources "")
foreach(effect IN LISTS snapshot_effects)
    list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/${effect}Node.cpp")
    if(EXISTS "${CURVE_ROOT}/Source/Plugins/${effect}Editor.cpp")
        list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/${effect}Editor.cpp")
    endif()
endforeach()

list(APPEND snapshot_sources "${CURVE_ROOT}/Source/Plugins/NamCapture.cpp"
    "${CURVE_ROOT}/Source/Plugins/ChordListener.cpp" "${CURVE_ROOT}/Source/Plugins/ChordModel.mm")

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
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/CurveFX_Snapshots_help/CurveFxHelp.h"
    CONTENT "#define CURVE_FX_HELP_URL \"${CURVE_FX_GUIDE}\"\n")
target_include_directories(CurveFX_Snapshots PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/CurveFX_Snapshots_help"
    "${CURVE_ROOT}/Source" "${CURVE_ROOT}/Source/Plugins")
target_compile_definitions(CurveFX_Snapshots PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)
target_link_libraries(CurveFX_Snapshots PRIVATE
    CurveFX_Nam
    "-framework CoreML"
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags)
