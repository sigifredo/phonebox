

// own
#include <AdbReverse.hpp>
#include <AdbClient.hpp>

// qt
#include <QDateTime>
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QRegularExpression>

#define CLASS_NAME "AdbReverse"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr int PollMs = 4000;
    const QString Rule = QStringLiteral("tcp:8765");
} // namespace

const QString AdbReverse::PanelActivity = QStringLiteral("net.oxog.phonebox.deskpanel/.MainActivity");

AdbReverse::AdbReverse(ConfigStore &config, UsbLink &usb, QObject *parent)
    : QThread(parent)
    , config_(config)
    , usb_(usb)
{
}

AdbReverse::~AdbReverse() { stop(); }

QString AdbReverse::adb() const { return AdbClient::find(config_.adbPath()); }

QString AdbReverse::adbPath() const
{
    QMutexLocker locker(&lock_);

    return adbPath_;
}

QStringList AdbReverse::allDevices() const
{
    QMutexLocker locker(&lock_);

    return all_;
}

bool AdbReverse::connected() const
{
    QMutexLocker locker(&lock_);

    return !devices_.isEmpty();
}

QStringList AdbReverse::devices() const
{
    QMutexLocker locker(&lock_);

    return devices_;
}

bool AdbReverse::hasOwnRule(const QString &list) const
{
    for (const QString &line : list.split(QLatin1Char('\n')))
    {
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("[ \\t\\r]")), Qt::SkipEmptyParts);

        if (parts.size() >= 2 && parts[parts.size() - 2] == Rule && parts.last() == targetRule())
            return true;
    }

    return false;
}

void AdbReverse::lightPanel(const QString &adb, const QString &device)
{
    AdbClient::run(adb, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("input"), QStringLiteral("keyevent"), QStringLiteral("KEYCODE_WAKEUP")});
    AdbClient::run(adb, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("am"), QStringLiteral("start"), QStringLiteral("-n"), PanelActivity});
    PHONEBOX_INFO() << device << ": panel abierto";
}

QStringList AdbReverse::missingApp() const
{
    QMutexLocker locker(&lock_);

    return missingApp_;
}

void AdbReverse::readKey(const QString &adb, const QString &device)
{
    keyTriedAt_[device] = QDateTime::currentMSecsSinceEpoch();

    const QString dump = AdbClient::run(adb, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("dumpsys"), QStringLiteral("package"), UsbLink::Package}).output;
    QString key;

    if (UsbLink::ownsKeyProvider(dump))
        key = UsbLink::parseKey(AdbClient::run(adb, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("content"), QStringLiteral("query"), QStringLiteral("--uri"), UsbLink::KeyUri}).output);

    if (!key.isEmpty())
    {
        AdbClient::run(adb, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("content"), QStringLiteral("insert"), QStringLiteral("--uri"), UsbLink::PinUri, QStringLiteral("--bind"), QStringLiteral("fp:s:") + usb_.pin()});
        usb_.setKey(device, key);
        oldApp_.remove(device);

        return;
    }

    usb_.forget(device);

    if (!oldApp_.contains(device))
    {
        oldApp_.insert(device);
        PHONEBOX_WARNING() << device << ": la app PhoneBox del teléfono es demasiado vieja para la conexión USB de este agente; actualízala desde los ajustes";
    }
}

void AdbReverse::removeRules()
{
    const QString tool = adb();

    if (tool.isEmpty())
        return;

    // Solo las reglas que este agente puso: la regla de otro teléfono o de otro programa no se toca.
    for (const QString &device : std::as_const(reverseSet_))
        AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("reverse"), QStringLiteral("--remove"), Rule});

    reverseSet_.clear();
}

void AdbReverse::round()
{
    const QString tool = adb();

    {
        QMutexLocker locker(&lock_);

        adbPath_ = tool;
    }

    if (tool.isEmpty())
    {
        setDevices({}, {});
        setStatus(QStringLiteral("adb no encontrado: instala las platform-tools o indica adbPath en los ajustes"));

        return;
    }

    const AdbClient::Result listed = AdbClient::run(tool, {QStringLiteral("devices")});

    if (!listed.ok())
    {
        setStatus(QStringLiteral("adb no responde"));

        return;
    }

    QStringList all;
    const QStringList lines = listed.output.split(QLatin1Char('\n'));

    for (int i = 1; i < lines.size(); ++i)
    {
        const QStringList parts = lines[i].trimmed().split(QLatin1Char('\t'));

        if (parts.size() == 2 && parts[1] == QLatin1String("device"))
            all.append(parts[0]);
    }

    QStringList mine;

    for (const QString &serial : std::as_const(all))
        if (config_.usesUsbDevice(serial))
            mine.append(serial);

    setDevices(all, mine);
    seen_.intersect(QSet<QString>(mine.begin(), mine.end()));
    usb_.retain(QSet<QString>(mine.begin(), mine.end()));
    reverseSet_.intersect(QSet<QString>(mine.begin(), mine.end()));

    for (const QString &gone : keyTriedAt_.keys())
        if (!mine.contains(gone))
            keyTriedAt_.remove(gone);

    if (mine.isEmpty())
    {
        setStatus(QStringLiteral("ningún teléfono conectado, esperando..."));

        return;
    }

    // Una petición con una clave que el agente no conoce (app reinstalada, datos borrados): se vuelve a pedir.
    const bool refreshKeys = usb_.takeUnknownKey();
    const QJsonObject display = config_.get().value(QStringLiteral("display")).toObject();

    for (const QString &device : std::as_const(mine))
    {
        const AdbClient::Result list = AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("reverse"), QStringLiteral("--list")});

        if (!list.ok())
        {
            PHONEBOX_WARNING() << device << ": no se pudo listar las reglas de adb reverse";

            continue;
        }

        const bool ruled = hasOwnRule(list.output);
        const qint64 window = usb_.hasKey(device) && !refreshKeys ? KeyRefreshMs : KeyRetryMs;
        const bool keyed = keyTriedAt_.contains(device) && QDateTime::currentMSecsSinceEpoch() - keyTriedAt_.value(device) < window;

        if (ruled && keyed && !missingApp().contains(device))
            continue;

        // ¿Está la app? (el agente pudo instalarse solo, con winget o Scoop)
        const bool installed = AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("pm"), QStringLiteral("path"), UsbLink::Package}).output.contains(QStringLiteral("package:"));

        {
            QMutexLocker locker(&lock_);

            missingApp_.removeAll(device);

            if (!installed)
                missingApp_.append(device);
        }

        if (!installed)
        {
            setStatus(QStringLiteral("%1: la app PhoneBox no está instalada en el teléfono").arg(device));

            continue;
        }

        if (!keyed)
            readKey(tool, device);

        if (ruled)
            continue;

        const AdbClient::Result set = AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("reverse"), Rule, targetRule()});

        if (!set.ok())
        {
            PHONEBOX_WARNING() << device << ": adb reverse falló:" << set.output.trimmed();

            continue;
        }

        reverseSet_.insert(device);

        // Un teléfono recién conectado se despierta y abre el panel (si Pantalla › abrir al conectar no lo impide).
        if (!seen_.contains(device) && display.value(QStringLiteral("openOnConnect")).toBool(true))
            lightPanel(tool, device);
        else
            PHONEBOX_INFO() << device << ": adb reverse puesto";

        seen_.insert(device);
    }

    // Pantalla › mantener despierto: sin salvapantallas y encendida mientras se carga.
    if (display.value(QStringLiteral("keepAwake")).toBool(true) && display.value(QStringLiteral("standby")).toString(QStringLiteral("off")) == QLatin1String("off"))
    {
        for (const QString &device : std::as_const(mine))
        {
            if (awake_.contains(device) || missingApp().contains(device))
                continue;

            for (const char *key : {"screensaver_enabled", "screensaver_activate_on_dock", "screensaver_activate_on_sleep"})
                AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("settings"), QStringLiteral("put"), QStringLiteral("secure"), QLatin1String(key), QStringLiteral("0")});

            AdbClient::run(tool, {QStringLiteral("-s"), device, QStringLiteral("shell"), QStringLiteral("settings"), QStringLiteral("put"), QStringLiteral("global"), QStringLiteral("stay_on_while_plugged_in"), QStringLiteral("7")});
            awake_.insert(device);
            PHONEBOX_INFO() << device << ": salvapantallas apagado y pantalla encendida al cargar";
        }
    }

    awake_.intersect(QSet<QString>(mine.begin(), mine.end()));
    setStatus(QStringLiteral("teléfono conectado: %1").arg(mine.join(QStringLiteral(", "))));
}

void AdbReverse::run()
{
    while (!isInterruptionRequested())
    {
        round();

        for (int waited = 0; waited < PollMs && !isInterruptionRequested(); waited += 100)
            QThread::msleep(100);
    }

    removeRules();
}

void AdbReverse::setDevices(const QStringList &all, const QStringList &mine)
{
    bool changed = false;

    {
        QMutexLocker locker(&lock_);

        changed = devices_ != mine || all_ != all;
        all_ = all;
        devices_ = mine;
        missingApp_ = missingApp_.isEmpty() ? missingApp_ : [&]
        {
            QStringList kept;

            for (const QString &device : std::as_const(missingApp_))
                if (mine.contains(device))
                    kept.append(device);

            return kept;
        }();
    }

    if (changed)
        emit stateChanged();
}

void AdbReverse::setStatus(const QString &status)
{
    {
        QMutexLocker locker(&lock_);

        if (status_ == status)
            return;

        status_ = status;
    }

    PHONEBOX_INFO() << status;
    emit stateChanged();
}

void AdbReverse::stop()
{
    if (!isRunning())
        return;

    requestInterruption();
    wait(30000);
}

QString AdbReverse::status() const
{
    QMutexLocker locker(&lock_);

    return status_;
}

QString AdbReverse::targetRule() const { return QStringLiteral("tcp:%1").arg(usb_.port()); }
