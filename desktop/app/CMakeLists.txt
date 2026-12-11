# El agente de escritorio de PhoneBox.
#
#   phonebox-app  biblioteca con todo el agente (la enlazan el ejecutable y las pruebas).
#   phonebox-server el ejecutable: solo el arranque.
add_library(phonebox-app STATIC
    include/AdbClient.hpp
    include/AdbReverse.hpp
    include/Agent.hpp
    include/AppAudio.hpp
    include/AppCatalog.hpp
    include/ApprovalStore.hpp
    include/AppPaths.hpp
    include/AudioControl.hpp
    include/AudioEqualizer.hpp
    include/AutomationApi.hpp
    include/Autostart.hpp
    include/BatteryList.hpp
    include/BeaconAnnouncer.hpp
    include/BridgeApi.hpp
    include/BridgeEventStream.hpp
    include/BridgeStream.hpp
    include/BrowserGuard.hpp
    include/CameraFeeds.hpp
    include/ChargeGuard.hpp
    include/ClaudeHook.hpp
    include/ClaudeTranscript.hpp
    include/ClipboardBridge.hpp
    include/ClipboardHistory.hpp
    include/CodexHook.hpp
    include/CommandLine.hpp
    include/ConfigStore.hpp
    include/ConnectionPage.hpp
    include/ControlDeck.hpp
    include/CopilotApprovals.hpp
    include/CursorHook.hpp
    include/DeckActions.hpp
    include/DesktopProbes.hpp
    include/Dictation.hpp
    include/DisplayPage.hpp
    include/EventStream.hpp
    include/FeedProxy.hpp
    include/GeneralPage.hpp
    include/GpuMonitor.hpp
    include/GridLayout.hpp
    include/HomeAssistantSwitch.hpp
    include/HookApi.hpp
    include/HostMetrics.hpp
    include/HttpConnection.hpp
    include/HttpRequest.hpp
    include/HttpResponse.hpp
    include/HttpServer.hpp
    include/ImmichClient.hpp
    include/JpegSplitter.hpp
    include/KeySender.hpp
    include/Lan.hpp
    include/LevelMeters.hpp
    include/LlamaSwapMonitor.hpp
    include/Log.hpp
    include/LooseJson.hpp
    include/MediaArt.hpp
    include/MediaControl.hpp
    include/Mouse.hpp
    include/Mpris.hpp
    include/NotificationBridge.hpp
    include/OneTimeCode.hpp
    include/OptionsForm.hpp
    include/PageCanvas.hpp
    include/PagesPage.hpp
    include/PairingApi.hpp
    include/PairingCodes.hpp
    include/PairRequestDialog.hpp
    include/PairRequests.hpp
    include/PanelWidgets.hpp
    include/PcApi.hpp
    include/PhoneBattery.hpp
    include/PhoneRegistry.hpp
    include/PhotoFrame.hpp
    include/PiHook.hpp
    include/PrivacyMonitor.hpp
    include/ProcessList.hpp
    include/PushStore.hpp
    include/QrCode.hpp
    include/QrView.hpp
    include/QuotaMonitor.hpp
    include/RadioLogos.hpp
    include/RequestGate.hpp
    include/Restart.hpp
    include/RuleEngine.hpp
    include/SessionMonitor.hpp
    include/SettingsPage.hpp
    include/SettingsWindow.hpp
    include/Shortcuts.hpp
    include/ShortcutsPage.hpp
    include/ShortcutValues.hpp
    include/SingleInstance.hpp
    include/SleepTimer.hpp
    include/SpectrumAnalyzer.hpp
    include/StatusWindow.hpp
    include/SystemMonitor.hpp
    include/Texts.hpp
    include/TlsIdentity.hpp
    include/ToolRunner.hpp
    include/Trackpad.hpp
    include/Tray.hpp
    include/UsbLink.hpp
    include/WakeOnLan.hpp
    include/WebhookApi.hpp
    include/WebhookBody.hpp
    include/WidgetCatalog.hpp
    include/WifiAdb.hpp
    include/WorkBuddyHook.hpp
    src/AdbClient.cpp
    src/AdbReverse.cpp
    src/Agent.cpp
    src/AppAudio.cpp
    src/AppCatalog.cpp
    src/ApprovalStore.cpp
    src/AppPaths.cpp
    src/AudioControl.cpp
    src/AudioEqualizer.cpp
    src/AutomationApi.cpp
    src/Autostart.cpp
    src/BatteryList.cpp
    src/BeaconAnnouncer.cpp
    src/BridgeApi.cpp
    src/BridgeEventStream.cpp
    src/BridgeStream.cpp
    src/BrowserGuard.cpp
    src/CameraFeeds.cpp
    src/ChargeGuard.cpp
    src/ClaudeHook.cpp
    src/ClaudeTranscript.cpp
    src/ClipboardBridge.cpp
    src/ClipboardHistory.cpp
    src/CodexHook.cpp
    src/CommandLine.cpp
    src/ConfigStore.cpp
    src/ConnectionPage.cpp
    src/ControlDeck.cpp
    src/CopilotApprovals.cpp
    src/CursorHook.cpp
    src/DeckActions.cpp
    src/DesktopProbes.cpp
    src/Dictation.cpp
    src/DisplayPage.cpp
    src/EventStream.cpp
    src/FeedProxy.cpp
    src/GeneralPage.cpp
    src/GpuMonitor.cpp
    src/GridLayout.cpp
    src/HomeAssistantSwitch.cpp
    src/HookApi.cpp
    src/HttpConnection.cpp
    src/HttpRequest.cpp
    src/HttpResponse.cpp
    src/HttpServer.cpp
    src/ImmichClient.cpp
    src/JpegSplitter.cpp
    src/KeySender.cpp
    src/Lan.cpp
    src/LevelMeters.cpp
    src/LlamaSwapMonitor.cpp
    src/Log.cpp
    src/LooseJson.cpp
    src/MediaArt.cpp
    src/MediaControl.cpp
    src/Mouse.cpp
    src/Mpris.cpp
    src/NotificationBridge.cpp
    src/OneTimeCode.cpp
    src/OptionsForm.cpp
    src/PageCanvas.cpp
    src/PagesPage.cpp
    src/PairingApi.cpp
    src/PairingCodes.cpp
    src/PairRequestDialog.cpp
    src/PairRequests.cpp
    src/PanelWidgets.cpp
    src/PcApi.cpp
    src/PhoneBattery.cpp
    src/PhoneRegistry.cpp
    src/PhotoFrame.cpp
    src/PiHook.cpp
    src/PrivacyMonitor.cpp
    src/ProcessList.cpp
    src/PushStore.cpp
    src/QrCode.cpp
    src/QrView.cpp
    src/QuotaMonitor.cpp
    src/RadioLogos.cpp
    src/RequestGate.cpp
    src/Restart.cpp
    src/RuleEngine.cpp
    src/SessionMonitor.cpp
    src/SettingsWindow.cpp
    src/Shortcuts.cpp
    src/ShortcutsPage.cpp
    src/ShortcutValues.cpp
    src/SingleInstance.cpp
    src/SleepTimer.cpp
    src/SpectrumAnalyzer.cpp
    src/StatusWindow.cpp
    src/SystemMonitor.cpp
    src/Texts.cpp
    src/TlsIdentity.cpp
    src/ToolRunner.cpp
    src/Trackpad.cpp
    src/Tray.cpp
    src/UsbLink.cpp
    src/WakeOnLan.cpp
    src/WebhookApi.cpp
    src/WebhookBody.cpp
    src/WifiAdb.cpp
    src/WorkBuddyHook.cpp
    src/WidgetCatalog.cpp
)

# Una implementación de HostMetrics y de KeySender por sistema operativo.
if(WIN32)
    target_sources(phonebox-app PRIVATE src/HostMetrics_win.cpp src/KeySender_win.cpp src/Mouse_win.cpp)
    target_link_libraries(phonebox-app PUBLIC iphlpapi ws2_32)
elseif(APPLE)
    target_sources(phonebox-app PRIVATE src/HostMetrics_mac.cpp src/KeySender_mac.cpp src/Mouse_mac.cpp)
else()
    target_sources(phonebox-app PRIVATE src/HostMetrics_linux.cpp src/KeySender_linux.cpp src/Mouse_linux.cpp)

    # El ratón del trackpad pulsa de verdad con XTest si está; si no, con xdotool o ydotool.
    find_package(PkgConfig QUIET)

    if(PkgConfig_FOUND)
        pkg_check_modules(XTEST IMPORTED_TARGET xtst x11)

        if(XTEST_FOUND)
            target_link_libraries(phonebox-app PUBLIC PkgConfig::XTEST)
            target_compile_definitions(phonebox-app PUBLIC PHONEBOX_HAS_XTEST)
        endif()
    endif()
    target_link_libraries(phonebox-app PUBLIC Qt6::DBus)
    target_compile_definitions(phonebox-app PUBLIC PHONEBOX_HAS_DBUS)
endif()

# Una sola copia: los JSON del agente .NET se incorporan por recursos hasta que este lo reemplace.
set(PHONEBOX_ASSETS ${PROJECT_SOURCE_DIR}/../agent/PhoneBox.Agent)
qt_add_resources(phonebox-app "phonebox_assets" PREFIX "/assets" BASE ${PHONEBOX_ASSETS}
    FILES
        ${PHONEBOX_ASSETS}/config.default.json
        ${PHONEBOX_ASSETS}/config.default.linux.json
        ${PHONEBOX_ASSETS}/config.default.macos.json
        ${PHONEBOX_ASSETS}/templates.json
        ${PHONEBOX_ASSETS}/widgets.json
        ${PHONEBOX_ASSETS}/phonebox.ico
)

target_include_directories(phonebox-app PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(phonebox-app PUBLIC
    PHONEBOX_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(phonebox-app PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    OpenSSL::Crypto
)

qt_add_executable(phonebox-server
    src/main.cpp
)

target_link_libraries(phonebox-server PRIVATE phonebox-app)
install(TARGETS phonebox-server RUNTIME DESTINATION bin)
