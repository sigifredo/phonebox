

#ifndef AGENT_HPP
#define AGENT_HPP

// own
#include <AdbReverse.hpp>
#include <AppCatalog.hpp>
#include <ApprovalStore.hpp>
#include <AudioControl.hpp>
#include <BeaconAnnouncer.hpp>
#include <BridgeStream.hpp>
#include <CameraFeeds.hpp>
#include <ChargeGuard.hpp>
#include <ClipboardBridge.hpp>
#include <ClipboardHistory.hpp>
#include <ConfigStore.hpp>
#include <CopilotApprovals.hpp>
#include <DesktopProbes.hpp>
#include <EventStream.hpp>
#include <HttpServer.hpp>
#include <LlamaSwapMonitor.hpp>
#include <MediaControl.hpp>
#include <NotificationBridge.hpp>
#include <PairingApi.hpp>
#include <PairingCodes.hpp>
#include <PairRequests.hpp>
#include <PhoneRegistry.hpp>
#include <PhotoFrame.hpp>
#include <PrivacyMonitor.hpp>
#include <ProcessList.hpp>
#include <PushStore.hpp>
#include <QuotaMonitor.hpp>
#include <RadioLogos.hpp>
#include <RequestGate.hpp>
#include <RuleEngine.hpp>
#include <SessionMonitor.hpp>
#include <SpectrumAnalyzer.hpp>
#include <SystemMonitor.hpp>
#include <TlsIdentity.hpp>
#include <UsbLink.hpp>

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

// std
#include <memory>

/**
 * @brief El agente: tres servidores (local, USB y Wi-Fi), las rutas del panel y los monitores que las alimentan.
 *
 * - Local, en 127.0.0.1 y sin TLS: los ajustes, los hooks y los webhooks.
 * - USB, en un puerto libre de la interfaz local con TLS: el destino de `adb reverse`; exige la clave de la app del teléfono.
 * - Wi-Fi, en 0.0.0.0 con TLS y solo si `lan.enabled`.
 */
class Agent : public QObject
{
    Q_OBJECT

public:
    explicit Agent(int port, QObject *parent = nullptr);

    ~Agent() override;

    /// @brief Puerto local por defecto (`--port` lo cambia).
    static constexpr int DefaultPort = 8765;

    /// @brief El estado del bloque ADB, para la bandeja y para `/api/info`.
    const AdbReverse &adb() const;

    ConfigStore &config();

    /// @brief Puerto del Wi-Fi, o 0 si está apagado.
    int lanPort() const;

    /// @brief Los códigos de emparejamiento.
    PairingCodes &pairing();

    /// @brief Lo que las rutas del Wi-Fi y la ventana de ajustes saben del agente.
    PairingApi::Context pairingContext() const;

    /// @brief Las solicitudes de emparejamiento de teléfonos que encontraron este PC.
    PairRequests &pairRequests();

    /// @brief true si hay un teléfono: por USB, o un flujo abierto en los últimos segundos (también Wi-Fi).
    bool phoneConnected() const;

    int port() const;

    /// @brief Abre los puertos y arranca los monitores. Devuelve el motivo del fallo, o vacío.
    QString start();

    /// @brief Quita las reglas de adb y cierra los servidores.
    void stop();

    /// @brief Puerto del túnel USB (de la interfaz local).
    int usbPort() const;

    /// @brief `USB`, `Wi-Fi` o vacío si no hay teléfono.
    QString via() const;

private:
    std::unique_ptr<AdbReverse> adb_;
    ApprovalStore approvals_;
    mutable AppCatalog apps_;
    mutable AudioControl audio_;
    std::unique_ptr<BeaconAnnouncer> beacon_;
    BridgeStream bridgeStream_;
    CameraFeeds cameras_;
    ChargeGuard charge_;
    ClipboardHistory clipboard_;
    ClipboardBridge clipboardBridge_;
    ConfigStore config_;
    CopilotApprovals copilot_;
    DesktopProbes desktop_;
    std::unique_ptr<RequestGate> gate_;
    TlsIdentity identity_;
    int lanConfiguredPort_ = 0;
    int lanPort_ = 0;
    QString lanPortProblem_;
    LlamaSwapMonitor llamaSwap_;
    std::unique_ptr<HttpServer> local_;
    mutable MediaControl media_;
    mutable QJsonValue mediaAudio_;
    mutable QString mediaAudioApp_;
    mutable qint64 mediaAudioAt_ = 0;
    SystemMonitor monitor_;
    std::unique_ptr<NotificationBridge> notifications_;
    PairingCodes pairing_;
    mutable PairRequests pairRequests_;
    PhoneRegistry phones_;
    qint64 phoneSeenAt_ = 0;
    PhotoFrame photos_;
    int port_;
    PrivacyMonitor privacy_;
    ProcessList processes_;
    PushStore push_;
    QuotaMonitor quotas_;
    RadioLogos radioLogos_;
    RuleEngine rules_;
    SessionMonitor sessions_;
    SpectrumAnalyzer spectrum_;
    std::unique_ptr<UsbLink> usb_;
    std::unique_ptr<HttpServer> usbServer_;
    std::unique_ptr<HttpServer> wifi_;

    bool bridgeSwitch(const QString &name) const;
    QJsonObject catalog() const;
    void handle(const HttpRequest &request, HttpResponder responder);
    QJsonObject info() const;
    QJsonValue mediaAudio() const;
    QJsonArray phonesJson() const;
    QPair<bool, bool> privacyWanted() const;
    HttpResponse route(const HttpRequest &request);
    RuleEngine::Actions ruleActions();
    RuleEngine::Probes ruleProbes();
    HttpResponse runShortcut(const HttpRequest &request, const QString &id);
    QJsonObject stateJson(const QString &device) const;
};

#endif
