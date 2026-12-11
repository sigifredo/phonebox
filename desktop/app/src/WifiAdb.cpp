

// own
#include <AdbClient.hpp>
#include <ConfigStore.hpp>
#include <Texts.hpp>
#include <WifiAdb.hpp>

// qt
#include <QRegularExpression>
#include <QTimer>

// std
#include <memory>

#define CLASS_NAME "WifiAdb"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

WifiAdb::WifiAdb(const ConfigStore &config, QObject *parent)
    : QObject(parent)
    , config_(config)
{
}

QString WifiAdb::connectFailure(const QString &output)
{
    for (const QString &line : output.split(QLatin1Char('\n')))
        if (line.trimmed().startsWith(QStringLiteral("connected to ")) || line.trimmed().startsWith(QStringLiteral("already connected to ")))
            return {};

    if (output.contains(QStringLiteral("failed to authenticate")))
        return QStringLiteral("notPaired");

    if (output.contains(QStringLiteral("failed to connect")) || output.contains(QStringLiteral("cannot connect")))
        return QStringLiteral("unreachable");

    return QStringLiteral("connectFailed");
}

void WifiAdb::connectTo(const QString &address, std::function<void(Outcome)> done) { run(false, address, {}, std::move(done)); }

QString WifiAdb::describe(const QString &kind)
{
    if (kind == QLatin1String("address"))
        return Texts::txt("Escribe la dirección IP y el puerto que muestra el teléfono, como 192.168.1.20:37000.", "Enter the IP address and port shown on the phone, such as 192.168.1.20:37000.", "Saisissez l'adresse IP et le port affichés sur le téléphone, comme 192.168.1.20:37000.");

    if (kind == QLatin1String("code"))
        return Texts::txt("Escribe el código de seis cifras que muestra el teléfono.", "Enter the six-digit pairing code shown on the phone.", "Saisissez le code à six chiffres affiché sur le téléphone.");

    if (kind == QLatin1String("adb"))
        return Texts::txt("ADB no está disponible. Revisa la ruta de las herramientas de Android.", "ADB is unavailable. Check the path to Android Platform Tools.", "ADB est indisponible. Vérifiez le chemin des outils Android.");

    if (kind == QLatin1String("busy"))
        return Texts::txt("Otra petición de ADB por Wi-Fi sigue en curso.", "Another Wi-Fi ADB request is still running.", "Une autre requête ADB Wi-Fi est en cours.");

    if (kind == QLatin1String("wrongCode"))
        return Texts::txt("El código es incorrecto o el teléfono cerró el diálogo. Abre un código nuevo en el teléfono e inténtalo otra vez.", "Wrong pairing code, or the phone closed the pairing dialog. Open a new code on the phone and try again.", "Code incorrect, ou le téléphone a fermé la boîte de dialogue. Ouvrez un nouveau code et réessayez.");

    if (kind == QLatin1String("unreachable"))
        return Texts::txt("El teléfono no contestó en esa dirección. Revisa la dirección y el puerto, y que estén en la misma red.", "The phone did not answer at that address. Check the address and port, and that both are on the same network.", "Le téléphone n'a pas répondu à cette adresse. Vérifiez l'adresse, le port et que les deux sont sur le même réseau.");

    if (kind == QLatin1String("notPaired"))
        return Texts::txt("El teléfono rechazó la conexión. Empareja primero este equipo.", "The phone refused the connection. Pair this computer first.", "Le téléphone a refusé la connexion. Associez d'abord cet ordinateur.");

    if (kind == QLatin1String("pairFailed"))
        return Texts::txt("Falló el emparejamiento. Abre un código nuevo en el teléfono y revisa el puerto de emparejamiento.", "ADB pairing failed. Open a new pairing code on the phone and check the pairing port.", "L'association a échoué. Ouvrez un nouveau code et vérifiez le port d'association.");

    return Texts::txt("Falló la conexión de ADB. Revisa la dirección y el puerto de la pantalla principal de la depuración inalámbrica.", "ADB connection failed. Check the address and port on the main Wireless debugging screen.", "La connexion ADB a échoué. Vérifiez l'adresse et le port de l'écran principal du débogage sans fil.");
}

bool WifiAdb::isCode(const QString &code)
{
    static const QRegularExpression sixDigits(QStringLiteral("^[0-9]{6}$"));

    return sixDigits.match(code).hasMatch();
}

bool WifiAdb::isLocalNetwork(const QHostAddress &ip)
{
    if (ip.isLoopback())
        return true;

    if (ip.protocol() == QAbstractSocket::IPv4Protocol)
    {
        const quint32 v4 = ip.toIPv4Address();

        return (v4 >> 24) == 10 || (v4 >> 20) == ((172u << 4) | 1) || (v4 >> 16) == ((192u << 8) | 168) || (v4 >> 16) == ((169u << 8) | 254) || (v4 >> 22) == ((100u << 2) | 1);
    }

    const Q_IPV6ADDR v6 = ip.toIPv6Address();

    // fc00::/7 (locales únicas) y fe80::/10 (enlace local).
    return (v6[0] & 0xfe) == 0xfc || (v6[0] == 0xfe && (v6[1] & 0xc0) == 0x80);
}

void WifiAdb::pair(const QString &address, const QString &code, std::function<void(Outcome)> done) { run(true, address, code, std::move(done)); }

QString WifiAdb::pairFailure(const QString &output)
{
    if (output.contains(QStringLiteral("Successfully paired to ")))
        return {};

    if (output.contains(QStringLiteral("Wrong password")))
        return QStringLiteral("wrongCode");

    if (output.contains(QStringLiteral("Unable to start pairing client")))
        return QStringLiteral("unreachable");

    return QStringLiteral("pairFailed");
}

bool WifiAdb::parseEndpoint(const QString &value, QString &address)
{
    static const QRegularExpression pattern(QStringLiteral("^(?:(?<v4>[0-9]{1,3}(?:\\.[0-9]{1,3}){3})|\\[(?<v6>[0-9A-Fa-f:.]+)\\]):(?<port>[0-9]{1,5})$"));

    address.clear();

    const QString text = value.trimmed();

    if (text.isEmpty() || text.size() > 64)
        return false;

    const QRegularExpressionMatch match = pattern.match(text);

    if (!match.hasMatch())
        return false;

    const QString host = match.captured(QStringLiteral("v4")).isEmpty() ? match.captured(QStringLiteral("v6")) : match.captured(QStringLiteral("v4"));
    QHostAddress ip;
    bool portOk = false;
    const int port = match.captured(QStringLiteral("port")).toInt(&portOk);

    // La dirección debe estar escrita en su forma canónica (sin ceros de más): lo que se valida es lo que se manda.
    if (!ip.setAddress(host) || !portOk || port < 1 || port > 65535 || (ip.protocol() == QAbstractSocket::IPv4Protocol && ip.toString() != host) || !ip.scopeId().isEmpty())
        return false;

    // La depuración inalámbrica contesta en la red del teléfono: una dirección de internet se rechaza (y con ella 0.0.0.0, difusión y multidifusión).
    if (!isLocalNetwork(ip))
        return false;

    address = ip.protocol() == QAbstractSocket::IPv6Protocol ? QStringLiteral("[%1]:%2").arg(ip.toString()).arg(port) : QStringLiteral("%1:%2").arg(ip.toString()).arg(port);

    return true;
}

void WifiAdb::run(bool pairing, const QString &endpoint, const QString &code, std::function<void(Outcome)> done)
{
    QString address;

    if (!parseEndpoint(endpoint, address))
    {
        done({QStringLiteral("address")});

        return;
    }

    if (pairing && !isCode(code))
    {
        done({QStringLiteral("code")});

        return;
    }

    const QString adb = AdbClient::find(config_.adbPath());

    if (adb.isEmpty())
    {
        done({QStringLiteral("adb")});

        return;
    }

    if (busy_)
    {
        done({QStringLiteral("busy")});

        return;
    }

    busy_ = true;

    auto *process = new QProcess(this);
    auto finished = std::make_shared<bool>(false);
    const auto finish = [this, process, finished, pairing, address, done = std::move(done)](const QString &kind) {
        if (*finished)
            return;

        *finished = true;
        busy_ = false;

        // De la salida de adb solo se registra el tipo de fallo.
        if (kind.isEmpty())
            PHONEBOX_INFO() << (pairing ? "emparejado con" : "conectado a") << address;
        else
            PHONEBOX_WARNING() << (pairing ? "falló el emparejamiento con" : "falló la conexión a") << address << "(" << kind << ")";

        process->deleteLater();
        done({kind});
    };

    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(QStringLiteral("adb"));
    });
    connect(process, &QProcess::finished, this, [process, finish, pairing] {
        const QString output = QString::fromUtf8(process->readAll());

        finish(pairing ? pairFailure(output) : connectFailure(output));
    });
    QTimer::singleShot(TimeoutMs, process, [process, finish] {
        process->kill();
        finish(QStringLiteral("unreachable"));
    });
    process->start(adb, {pairing ? QStringLiteral("pair") : QStringLiteral("connect"), address});

    // El código va por la entrada estándar: adb lo pide cuando no es un argumento, y así no queda en ninguna línea de comandos.
    if (pairing)
        process->write((code + QLatin1Char('\n')).toUtf8());
}
