juce_add_gui_app(au_stability_worker
    BUNDLE_ID                       com.thomasderham.curve.au-stability-worker
    PRODUCT_NAME                    "AUStabilityWorker"
    PLUGINHOST_AU                   TRUE
    OSX_DEPLOYMENT_TARGET           14.2
    OSX_SYSROOT                     macosx
    PLIST_TO_MERGE "<plist><dict><key>LSMinimumSystemVersion</key><string>14.2</string><key>LSUIElement</key><true/><key>NSAppSleepDisabled</key><true/></dict></plist>"
    HARDENED_RUNTIME_ENABLED        TRUE
    HARDENED_RUNTIME_OPTIONS        com.apple.security.network.client com.apple.security.cs.disable-library-validation com.apple.security.cs.disable-executable-page-protection com.apple.security.cs.allow-jit com.apple.security.cs.allow-unsigned-executable-memory com.apple.security.cs.allow-dyld-environment-variables
)

juce_generate_juce_header(au_stability_worker)

target_sources(au_stability_worker PRIVATE
    au_stability_worker.mm
    ${CMAKE_SOURCE_DIR}/Source/UI/WindowArrangement.mm
)

# Curve's own window code, so the test locks windows exactly as Curve does
target_include_directories(au_stability_worker PRIVATE ${CMAKE_SOURCE_DIR}/Source/UI)

target_compile_definitions(au_stability_worker PRIVATE
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_PLUGINHOST_ARA=0
    JUCE_USE_CAMERA=0
    JUCE_USE_CDBURNER=0
    JUCE_USE_CDREADER=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
)

target_link_libraries(au_stability_worker PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

add_custom_command(TARGET au_stability_worker POST_BUILD
    COMMAND codesign --deep --force --options runtime --entitlements "${CMAKE_CURRENT_BINARY_DIR}/au_stability_worker_artefacts/JuceLibraryCode/au_stability_worker.entitlements" -s "-" "$<TARGET_BUNDLE_DIR:au_stability_worker>"
    COMMENT "Signing AUStabilityWorker.app with Hardened Runtime and AU hosting entitlements"
    VERBATIM
)
