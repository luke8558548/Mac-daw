cmake_minimum_required(VERSION 3.22)

project(TabLogicDAW VERSION 0.1.0 LANGUAGES C CXX)

if (APPLE)
    enable_language(OBJCXX)
    if (NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")
    endif()
    if (NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target macOS arch")
    endif()
endif()

option(JUCE_ENABLE_MODULE_SOURCE_GROUPS "Enable Module Source Groups" ON)

add_subdirectory(tracktion_engine/modules/juce ./cmake_build_juce)
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ARA_SDK/ARA_API/ARAInterface.h")
    juce_set_ara_sdk_path("${CMAKE_CURRENT_SOURCE_DIR}/third_party/ARA_SDK")
    set(PROSODY_HAS_ARA_SDK TRUE)
else()
    set(PROSODY_HAS_ARA_SDK FALSE)
endif()
add_subdirectory(tracktion_engine/modules ./cmake_build_tracktion)

juce_add_gui_app(TabLogicDAW
    PRODUCT_NAME "Prosody Studio"
    COMPANY_NAME "Activate Music"
    BUNDLE_ID "nz.activatemusic.prosodystudio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Icons/prosody_studio_512.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Prosody Studio needs audio input access to record tracks and use Voice AI Copilot."
    PLIST_TO_MERGE "<plist><dict><key>NSSpeechRecognitionUsageDescription</key><string>Prosody Studio uses macOS Speech Recognition so you can talk to the Studio AI Copilot hands-free.</string></dict></plist>"
)

target_sources(TabLogicDAW PRIVATE
    Source/Main.cpp
    Source/MainComponent.h
    Source/MainComponent.cpp
    Source/ProsodyVoiceInput.h
    Source/ProsodyVoiceInput.mm
    Source/StageLibraryVault.h
    Source/StageAiCopilot.h
    Source/TabLogicLookAndFeel.h
    Source/PluginHostView.h
    Source/PluginHostView.cpp
    Source/TimelineView.h
    Source/TimelineView.cpp
    Source/TimelineViewPaint.cpp
    Source/InspectorView.h
    Source/InspectorView.cpp
    Source/LevelMeterBar.h
    Source/TrackSends.h
    Source/TrackIcons.h
    Source/ProStudioDsp.h
    Source/ProLogicBeaters.h
    Source/SampleBrowserView.h
    Source/DrumSequencerView.h
    Source/PluginSlotMenu.h
    Source/ArrangementMarkers.h
    Source/SmartControlsView.h
    Source/MidiFxPlugin.h
    Source/NewTrackDialog.h
    Source/MusicalTypingWindow.h
    Source/LogicToolSelector.h
    Source/ProQ4CurveReader.h
    Source/AudioTakesAndFades.h
    Source/FlexWarpEngine.h
    Source/TrackFreezeEngine.h
    Source/LogicProjectImporter.h
    Source/LogicPluginMapperDialog.h
    Source/MidiControllerView.h
    Source/ChannelStripPresets.h
    Source/AiAssistantView.h
    Source/ClickSettings.h
    Source/PlayView.h
    Source/PlayView.cpp
    Source/PianoRollView.h
    Source/PianoRollView.cpp
    Source/MixerView.h
    Source/MixerView.cpp
    Source/EqWindow.h
    Source/EqWindow.cpp
    Source/TunerCard.h
    Source/SessionSync.h
    Source/SessionSync.cpp
    Source/SampleProject.h
    Source/TabLogicUIBehaviour.h
    Source/SelfTest.h
)

target_compile_features(TabLogicDAW PRIVATE cxx_std_20)

target_compile_definitions(TabLogicDAW PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TabLogicDAW,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TabLogicDAW,JUCE_VERSION>"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_ARA=$<BOOL:${PROSODY_HAS_ARA_SDK}>
    TRACKTION_ENABLE_ARA=$<BOOL:${PROSODY_HAS_ARA_SDK}>
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
)

if (PROSODY_HAS_ARA_SDK)
    target_include_directories(TabLogicDAW PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ARA_SDK")
endif()

if (CMAKE_SYSTEM_NAME MATCHES "Darwin")
    target_compile_options(TabLogicDAW PRIVATE -fno-aligned-allocation)
    target_link_libraries(TabLogicDAW PRIVATE "-framework Speech" "-framework AVFoundation")
endif()

target_link_libraries(TabLogicDAW PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_recommended_warning_flags
)

juce_generate_juce_header(TabLogicDAW)

if (APPLE)
    add_custom_command(TARGET TabLogicDAW POST_BUILD
        COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/sign_app.sh"
                "$<TARGET_BUNDLE_DIR:TabLogicDAW>"
                "nz.activatemusic.prosodystudio"
        COMMENT "Code-signing Prosody Studio.app (stable identity if present for persistent macOS Mic permission)"
    )
endif()

# ==============================================================================
# Prosody Stage — Live Stage Performance App (Keys Rack + Live Tracks + Drone)
# ==============================================================================
juce_add_gui_app(TabLogicLive
    PRODUCT_NAME "Prosody Stage"
    COMPANY_NAME "Activate Music"
    BUNDLE_ID "nz.activatemusic.prosodystage"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Icons/prosody_stage_512.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Prosody Stage needs audio input access for live performance and Voice AI Copilot."
    PLIST_TO_MERGE "<plist><dict><key>NSBluetoothAlwaysUsageDescription</key><string>Prosody Stage uses Bluetooth Low Energy to connect directly to Prosody Remote on your tablet without Wi-Fi.</string><key>NSSpeechRecognitionUsageDescription</key><string>Prosody Stage uses macOS Speech Recognition so you can speak commands to Stage AI Copilot.</string></dict></plist>"
)

target_sources(TabLogicLive PRIVATE
    Source/LiveAppMain.cpp
    Source/ProsodyVoiceInput.h
    Source/ProsodyVoiceInput.mm
    Source/StageLibraryVault.h
    Source/StageAiCopilot.h
    Source/LiveControllerRouter.h
    Source/LiveMidiMapper.h
    Source/LiveBluetoothRemote.h
    Source/LiveBluetoothRemote.mm
    Source/LiveKeysEngine.h
    Source/StageUiWidgets.h
    Source/LivePerformanceComponent.h
    Source/MixerView.h
    Source/MixerView.cpp
    Source/TabLogicLookAndFeel.h
    Source/ArrangementMarkers.h
    Source/TrackSends.h
    Source/TrackIcons.h
    Source/ProStudioDsp.h
    Source/ProLogicBeaters.h
    Source/SampleBrowserView.h
    Source/DrumSequencerView.h
    Source/PluginSlotMenu.h
    Source/MidiFxPlugin.h
    Source/LevelMeterBar.h
    Source/EqWindow.h
    Source/EqWindow.cpp
    Source/SessionSync.h
    Source/SessionSync.cpp
    Source/SampleProject.h
    Source/TabLogicUIBehaviour.h
)

target_compile_features(TabLogicLive PRIVATE cxx_std_20)

target_compile_definitions(TabLogicLive PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TabLogicLive,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TabLogicLive,JUCE_VERSION>"
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_PLUGINHOST_AU=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
)

if (CMAKE_SYSTEM_NAME MATCHES "Darwin")
    target_compile_options(TabLogicLive PRIVATE -fno-aligned-allocation)
    target_link_libraries(TabLogicLive PRIVATE "-framework CoreBluetooth" "-framework Speech" "-framework AVFoundation")
endif()

target_link_libraries(TabLogicLive PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_recommended_warning_flags
)

juce_generate_juce_header(TabLogicLive)

if (APPLE)
    add_custom_command(TARGET TabLogicLive POST_BUILD
        COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/sign_app.sh"
                "$<TARGET_BUNDLE_DIR:TabLogicLive>"
                "nz.activatemusic.prosodystage"
        COMMENT "Code-signing Prosody Stage.app"
    )
endif()
