cmake_minimum_required(VERSION 3.22)
project(Curve VERSION 2.2.0)

set(CMAKE_OSX_DEPLOYMENT_TARGET "14.2" CACHE STRING "Minimum macOS version" FORCE)
set(CMAKE_OSX_SYSROOT "macosx" CACHE STRING "Use the latest installed macOS SDK")
# For day-to-day work (scripts/build.sh, into build-dev): this Mac's architecture only and no
# link-time optimization, so a small change builds in seconds. Releases leave it off
option(CURVE_DEV "Faster development build: this Mac's architecture only, no LTO" OFF)

if(CURVE_DEV)
    set(CMAKE_OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()

add_compile_definitions(MAC_OS_X_VERSION_MIN_REQUIRED=140200)
add_compile_options(-Wno-deprecated-declarations)

add_subdirectory(JUCE)

juce_add_gui_app(Curve
    APP_CATEGORY                    public.app-category.music
    BUNDLE_ID                       com.thomasderham.curve
    ICON_BIG                        "${CMAKE_CURRENT_SOURCE_DIR}/Source/CurveAppIcon.png"
    MICROPHONE_PERMISSION_ENABLED   TRUE
    MICROPHONE_PERMISSION_TEXT      "Curve requires access to your audio interface to operate. If you don't select an external audio interface, the microphone might be selected."
    BLUETOOTH_PERMISSION_ENABLED    TRUE
    BLUETOOTH_PERMISSION_TEXT       "Curve requires access to Bluetooth to connect to Bluetooth MIDI devices."
    BACKGROUND_AUDIO_ENABLED        TRUE
    PLUGINHOST_AU                   TRUE
    OSX_DEPLOYMENT_TARGET           14.2
    OSX_SYSROOT                     macosx
    PLIST_TO_MERGE "<plist><dict><key>CFBundleLocalizations</key><array><string>en</string><string>de</string><string>es</string><string>fr</string><string>hi</string><string>ja</string><string>ko</string><string>pt</string><string>zh-Hans</string></array><key>CFBundleHelpBookFolder</key><string>Curve.help</string><key>CFBundleHelpBookName</key><string>com.thomasderham.curve.help</string><key>LSMinimumSystemVersion</key><string>14.2</string><key>LSUIElement</key><true/><key>NSAppSleepDisabled</key><true/><key>NSAppleEventsUsageDescription</key><string>Curve controls Music and Spotify from its Music Remote plug-in: what is playing, playing and pausing, and searching your library.</string><key>NSAudioCaptureUsageDescription</key><string>Curve needs audio access to capture and process system audio.</string><key>NSBluetoothAlwaysUsageDescription</key><string>Curve requires access to Bluetooth to connect to Bluetooth MIDI devices.</string><key>NSBluetoothPeripheralUsageDescription</key><string>Curve requires access to Bluetooth to connect to Bluetooth MIDI devices.</string></dict></plist>"
    HARDENED_RUNTIME_ENABLED        TRUE
    HARDENED_RUNTIME_OPTIONS        com.apple.security.device.audio-input com.apple.security.network.client com.apple.security.cs.disable-library-validation com.apple.security.cs.disable-executable-page-protection com.apple.security.cs.allow-jit com.apple.security.cs.allow-unsigned-executable-memory com.apple.security.cs.allow-dyld-environment-variables com.apple.security.automation.apple-events
)

juce_generate_juce_header(Curve)

target_sources(Curve PRIVATE
    Source/AudioConstants.h
    Source/AudioDiagnostics.h
    Source/AudioDiagnostics.mm
    Source/HostStartup.cpp
    Source/Midi/MidiControlEngine.cpp
    Source/Midi/MidiMapping.cpp
    Source/Plugins/ABSwitchNode.cpp
    Source/Plugins/ABSwitchEditor.cpp
    Source/Plugins/MeterEditor.cpp
    Source/Plugins/AudioRecorderNode.cpp
    Source/Plugins/AudioRecorderEditor.cpp
    Source/Plugins/ClipperNode.cpp
    Source/Plugins/CompressorNode.cpp
    Source/Plugins/NoiseGateNode.cpp
    Source/Plugins/NoiseGateEditor.cpp
    Source/Plugins/CrossfeedNode.cpp
    Source/Plugins/DelayNode.cpp
    Source/Plugins/GainNode.cpp
    Source/Plugins/IOConfigurationWindow.cpp
    Source/Plugins/InternalPlugins.cpp
    Source/Plugins/InvertPhaseNode.cpp
    Source/Plugins/MasterNodes.cpp
    Source/Plugins/MeterNode.cpp
    Source/Plugins/MidSideNode.cpp
    Source/Plugins/ModulationNode.cpp
    Source/Plugins/PanNode.cpp
    Source/Plugins/PluginGraph.cpp
    Source/Plugins/PhaserNode.cpp
    Source/Plugins/EnvelopeFilterNode.cpp
    Source/Plugins/PitchNode.cpp
    Source/Plugins/PitchEditor.cpp
    Source/Plugins/TapeEchoNode.cpp
    Source/Plugins/TapeEchoEditor.cpp
    Source/Plugins/TremoloNode.cpp
    Source/Plugins/TunerNode.cpp
    Source/Plugins/TunerEditor.cpp
    Source/Plugins/RecordingNormalizer.cpp
    Source/Plugins/ReverbNode.cpp
    Source/Plugins/ResonatorNode.cpp
    Source/Plugins/ResonatorEditor.cpp
    Source/Plugins/WidenerNode.cpp
    Source/Plugins/WidenerEditor.cpp
    Source/Plugins/DigitalDelayNode.cpp
    Source/Plugins/DigitalDelayEditor.cpp
    Source/Plugins/GranularNode.cpp
    Source/Plugins/GranularEditor.cpp
    Source/Plugins/IRLoaderNode.cpp
    Source/Plugins/IRLoaderEditor.cpp
    Source/Plugins/MatrixConvolverNode.cpp
    Source/Plugins/MatrixConvolverEditor.cpp
    Source/Plugins/IRCaptureNode.cpp
    Source/Plugins/IRCaptureEditor.cpp
    Source/Plugins/NamCapture.cpp
    Source/Plugins/NamCaptureNode.cpp
    Source/Plugins/NamCaptureEditor.cpp
    Source/Plugins/NamLoaderNode.cpp
    Source/Plugins/NamLoaderEditor.cpp
    Source/Plugins/GraphicEqNode.cpp
    Source/Plugins/GraphicEqEditor.cpp
    Source/Plugins/ExciterNode.cpp
    Source/Plugins/GuitarAmpNode.cpp
    Source/Plugins/GuitarAmpEditor.cpp
    Source/Plugins/BassAmpNode.cpp
    Source/Plugins/BassAmpEditor.cpp
    Source/Plugins/DeEsserNode.cpp
    Source/Plugins/DeEsserEditor.cpp
    Source/Plugins/RotaryNode.cpp
    Source/Plugins/RotaryEditor.cpp
    Source/Plugins/ChordsNode.cpp
    Source/Plugins/ChordsEditor.cpp
    Source/Plugins/ChordListener.cpp
    Source/Plugins/HarmonyIdeasNode.cpp
    Source/Plugins/HarmonyIdeasEditor.cpp
    Source/Plugins/ChordModel.mm
    Source/Plugins/VolumeNode.cpp
    Source/Plugins/SaturationNode.cpp
    Source/Plugins/ScoreViewerNode.cpp
    Source/Plugins/TransportNode.cpp
    Source/Plugins/LooperNode.cpp
    Source/Plugins/LooperEditor.cpp
    Source/Plugins/PlayerNode.cpp
    Source/Plugins/LoopPlayerNode.cpp
    Source/Plugins/LoopPlayerEditor.cpp
    Source/Loops/LoopLibrary.cpp
    Source/Loops/LoopIndex.cpp
    Source/Loops/LoopDetector.cpp
    Source/Loops/SystemMusicAnalysis.cpp
    Source/Loops/DawLoopDatabase.cpp
    Source/Plugins/MetronomeNode.cpp
    Source/Plugins/MetronomeEditor.cpp
    Source/Plugins/MusicNode.cpp
    Source/Plugins/PdfView.mm
    Source/Plugins/SpeakerEmulationEditor.cpp
    Source/Plugins/SpeakerEmulationNode.cpp
    Source/Plugins/StereoUtilityNode.cpp
    Source/Plugins/LoopbackCapture.h
    Source/Plugins/LoopbackCapture.mm
    Source/Plugins/LoopbackLeftOutApps.h
    Source/Plugins/LoopbackRing.h
    Source/Plugins/LoopbackTap.h
    Source/Plugins/LoopbackTap.mm
    Source/Plugins/OutputInterfaceLoopbackNode.mm
    Source/Plugins/MusicAppNotifications.h
    Source/Plugins/MusicAppNotifications.mm
    Source/UI/GraphEditorPanel.cpp
    Source/UI/LoopbackAppsComponent.h
    Source/UI/MacApps.h
    Source/UI/MacApps.mm
    Source/UI/ApplicationsFolder.h
    Source/UI/ApplicationsFolder.mm
    Source/UI/DockIconManager.h
    Source/UI/DockIconManager.mm
    Source/UI/HelpBookManager.h
    Source/UI/HelpBookManager.mm
    Source/UI/IdleReleaseController.h
    Source/UI/IdleReleaseController.mm
    Source/UI/LoginItemManager.mm
    Source/UI/MainHostWindow.cpp
    Source/UI/MicrophonePermission.h
    Source/UI/AudioProblems.h
    Source/UI/MicrophonePermission.mm
    Source/UI/AppReplacement.h
    Source/UI/PresetSaveDialog.cpp
    Source/UI/PluginChangeWatcher.cpp
    Source/UI/SystemSleepManager.h
    Source/UI/SystemSleepManager.mm
    Source/UI/VolumeKeyManager.h
    Source/UI/VolumeKeyManager.mm
    Source/Calibration/AUNBandEQConverter.mm
    Source/Calibration/AutoEQDataManager.cpp
    Source/UI/GlobalShortcutManager.mm
    Source/UI/WindowArrangement.mm
    Source/UI/MenuBarPanel.mm
    Source/UI/OnlineCalibrationDialog.cpp)
target_compile_definitions(Curve PRIVATE
    JUCE_CONTENT_SHARING=1
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_PLUGINHOST_LV2=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_ARA=0
    JUCE_USE_CAMERA=0
    JUCE_USE_CDBURNER=0
    JUCE_USE_CDREADER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_VST3_HOST_CROSS_PLATFORM_UID=1
    JUCE_WEB_BROWSER=0
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)

# The NAM Loader's engine: NeuralAmpModelerCore and AudioDSPTools's resampler (both MIT, pinned
# submodules), with Eigen and nlohmann/json, behind NamModel, the one file that includes them. Built
# on its own, optimized even in development builds (a model is too slow to play otherwise), with
# the upstream code's warnings off
file(GLOB CURVE_NAM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NeuralAmpModelerCore/NAM/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NeuralAmpModelerCore/NAM/wavenet/*.cpp")
# An object library, not a static one: each architecture registers itself from its own file, which
# nothing refers to, so a static library's linker would leave it out ("No config parser registered")
add_library(CurveNam OBJECT ${CURVE_NAM_SOURCES} Source/Plugins/NamModel.cpp)
target_include_directories(CurveNam SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NeuralAmpModelerCore"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NeuralAmpModelerCore/Dependencies/eigen"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/NeuralAmpModelerCore/Dependencies/nlohmann"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/AudioDSPTools")
target_compile_features(CurveNam PRIVATE cxx_std_20)
target_compile_definitions(CurveNam PRIVATE NAM_ENABLE_A2_FAST)
target_compile_options(CurveNam PRIVATE -O3 -w)
set_target_properties(CurveNam PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

target_link_libraries(Curve PRIVATE
    CurveNam
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    $<$<NOT:$<BOOL:${CURVE_DEV}>>:juce::juce_recommended_lto_flags>
    juce::juce_recommended_warning_flags
    "-framework CoreAudio"
    "-framework ServiceManagement"
    "-framework AVFoundation"
    "-framework Carbon"
    "-framework ApplicationServices"
    "-framework CoreML"
    sqlite3
    z
    "-framework PDFKit")

juce_add_bundle_resources_directory(Curve  ${CMAKE_CURRENT_SOURCE_DIR}/Source/Assets/)

# The Loop Player's detection checks with the system's music analysis where macOS has it (a Swift
# framework, so a small Swift bridge, built as a static library for each architecture and weakly
# linked, so Curve still opens on older macOS). Without swiftc or the framework, Curve's own
# detection alone.
if(APPLE)
    execute_process(COMMAND xcrun --find swiftc OUTPUT_VARIABLE CURVE_SWIFTC OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND xcrun --sdk macosx --show-sdk-path OUTPUT_VARIABLE CURVE_MACOS_SDK OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)

    if(CURVE_SWIFTC AND CURVE_MACOS_SDK AND EXISTS "${CURVE_MACOS_SDK}/System/Library/Frameworks/MusicUnderstanding.framework")
        set(CURVE_SWIFT_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/Source/Loops/SystemMusicAnalysis.swift")
        set(CURVE_SWIFT_LIB "${CMAKE_CURRENT_BINARY_DIR}/swift/libCurveSystemMusic.a")
        set(CURVE_SWIFT_SLICES)

        foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
            set(slice "${CMAKE_CURRENT_BINARY_DIR}/swift/${arch}/libCurveSystemMusic.a")
            add_custom_command(OUTPUT "${slice}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/swift/${arch}"
                COMMAND "${CURVE_SWIFTC}" -parse-as-library -O -whole-module-optimization
                        -target ${arch}-apple-macos${CMAKE_OSX_DEPLOYMENT_TARGET} -sdk "${CURVE_MACOS_SDK}"
                        -module-name CurveSystemMusic -emit-library -static
                        -Xfrontend -disable-autolink-framework -Xfrontend MusicUnderstanding
                        -o "${slice}" "${CURVE_SWIFT_SOURCE}"
                DEPENDS "${CURVE_SWIFT_SOURCE}"
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
                COMMENT "Building the system music analysis bridge (${arch})"
                VERBATIM)
            list(APPEND CURVE_SWIFT_SLICES "${slice}")
        endforeach()

        add_custom_command(OUTPUT "${CURVE_SWIFT_LIB}"
            COMMAND lipo -create ${CURVE_SWIFT_SLICES} -output "${CURVE_SWIFT_LIB}"
            DEPENDS ${CURVE_SWIFT_SLICES}
            VERBATIM)
        add_custom_target(CurveSystemMusic DEPENDS "${CURVE_SWIFT_LIB}")
        add_dependencies(Curve CurveSystemMusic)

        get_filename_component(CURVE_SWIFT_TOOLCHAIN_LIB "${CURVE_SWIFTC}" DIRECTORY)
        target_compile_definitions(Curve PRIVATE CURVE_SYSTEM_MUSIC_ANALYSIS=1)
        target_link_directories(Curve PRIVATE "${CURVE_MACOS_SDK}/usr/lib/swift" "${CURVE_SWIFT_TOOLCHAIN_LIB}/../lib/swift/macosx")
        target_link_libraries(Curve PRIVATE "${CURVE_SWIFT_LIB}" "-weak_framework MusicUnderstanding" "-Wl,-rpath,/usr/lib/swift")
    else()
        message(STATUS "Loop Player: no system music analysis (swiftc or the framework not found); Curve's own detection only")
    endif()
endif()

# The Chords plug-in's model, compiled for Core ML already (see third_party/chord-model/README.md).
# Before codesign, which seals the bundle's resources
foreach(model ChordsNeuralEngine ChordsCpu)
    add_custom_command(TARGET Curve POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/third_party/chord-model/${model}.mlmodelc"
                "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Resources/ChordModel/${model}.mlmodelc"
        COMMENT "Copying the chord model (${model})")
endforeach()

# The NAM Capture's sounds, and its trainer: a program of its own, so it's no part of what loads as
# Curve opens. For Apple silicon only, as training is untested on Intel
add_custom_command(TARGET Curve POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Resources/NamCapture"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nam-capture/playing.flac"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nam-capture/loudness.wav" "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Resources/NamCapture"
    COMMENT "Copying the NAM Capture's sounds")

if(APPLE)
    add_executable(CurveNamTrainer Source/NamTrainer/NamTrainer.mm)
    target_compile_features(CurveNamTrainer PRIVATE cxx_std_20)
    target_compile_options(CurveNamTrainer PRIVATE -fobjc-arc -O2)
    set_target_properties(CurveNamTrainer PROPERTIES OSX_ARCHITECTURES arm64
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/NamTrainer")
    target_link_libraries(CurveNamTrainer PRIVATE "-framework Foundation" "-framework AudioToolbox" "-framework Metal"
        "-framework MetalPerformanceShaders" "-framework MetalPerformanceShadersGraph")
    add_dependencies(Curve CurveNamTrainer)
    # So Curve is put together again when only the trainer has changed
    set_property(TARGET Curve APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/NamTrainer/CurveNamTrainer")
    add_custom_command(TARGET Curve POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Helpers"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:CurveNamTrainer>" "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Helpers/CurveNamTrainer"
        COMMENT "Copying the NAM Capture's trainer")

    # What captures the loopback's audio, in a process of its own (see LoopbackCaptureHost). The name is
    # what Activity Monitor shows, and as in LoopbackHelper.h
    juce_add_console_app(CurveLoopbackHelper PRODUCT_NAME "Curve Loopback Helper")
    target_sources(CurveLoopbackHelper PRIVATE Source/LoopbackHelper/LoopbackHelper.mm Source/Plugins/LoopbackTap.mm)
    target_compile_features(CurveLoopbackHelper PRIVATE cxx_std_20)
    target_compile_definitions(CurveLoopbackHelper PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_link_libraries(CurveLoopbackHelper PRIVATE juce::juce_audio_basics juce::juce_recommended_config_flags
        $<$<NOT:$<BOOL:${CURVE_DEV}>>:juce::juce_recommended_lto_flags> juce::juce_recommended_warning_flags
        "-framework CoreAudio")
    add_dependencies(Curve CurveLoopbackHelper)
    set_property(TARGET Curve APPEND PROPERTY LINK_DEPENDS "$<TARGET_FILE:CurveLoopbackHelper>")
    add_custom_command(TARGET Curve POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:CurveLoopbackHelper>" "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Helpers/Curve Loopback Helper"
        COMMENT "Copying the loopback helper"
        VERBATIM)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # Must run before codesign, which seals the bundle's resources
    add_custom_command(TARGET Curve POST_BUILD
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_help.py"
                --guide "${CMAKE_CURRENT_SOURCE_DIR}/docs/guide"
                --localization "${CMAKE_CURRENT_SOURCE_DIR}/localization"
                --resources "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Resources"
                --version "${PROJECT_VERSION}"
                --stamp "${CMAKE_CURRENT_BINARY_DIR}/help-book.stamp"
        COMMENT "Building the Curve Help book"
    )

    # Ad-hoc by default. macOS ties Accessibility access (used by the volume keys) to the
    # signature, and an ad-hoc signature changes with every build, so set this to a real
    # identity, e.g. -DCURVE_CODESIGN_IDENTITY="Developer ID Application: ...", to keep access
    # across rebuilds.
    set(CURVE_CODESIGN_IDENTITY "-" CACHE STRING "Identity for signing local builds of Curve.app")

    # The helpers first, each with only the permissions it needs: --deep would give them all of Curve's
    add_custom_command(TARGET Curve POST_BUILD
        COMMAND codesign --force --options runtime --identifier com.thomasderham.curve.nam-trainer -s "${CURVE_CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Helpers/CurveNamTrainer"
        COMMAND codesign --force --options runtime --identifier com.thomasderham.curve.loopback-helper --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/Source/LoopbackHelper/LoopbackHelper.entitlements" -s "${CURVE_CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_CONTENT_DIR:Curve>/Helpers/Curve Loopback Helper"
        COMMAND codesign --force --options runtime --entitlements "${CMAKE_CURRENT_BINARY_DIR}/Curve_artefacts/JuceLibraryCode/Curve.entitlements" -s "${CURVE_CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:Curve>"
        COMMENT "Signing Curve.app with Hardened Runtime and plugin hosting entitlements"
        VERBATIM
    )

    add_subdirectory(tests/au-stability EXCLUDE_FROM_ALL)
    add_subdirectory(tests/au-parallel EXCLUDE_FROM_ALL)
endif()
