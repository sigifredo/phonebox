

// own
#include <ClipboardBridge.hpp>

// qt
#include <QClipboard>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QMimeData>

namespace
{
    /// @brief Lo que se espera tras un cambio antes de leerlo: un gestor de contraseñas escribe la clave y, un momento después, su marca de «oculto».
    constexpr int SettleMs = 150;
} // namespace

ClipboardBridge::ClipboardBridge(BridgeStream &stream, std::function<bool()> enabled, QObject *parent)
    : QObject(parent)
    , enabled_(std::move(enabled))
    , stream_(stream)
{
    settle_.setSingleShot(true);
    settle_.setInterval(SettleMs);

    connect(&settle_, &QTimer::timeout, this, &ClipboardBridge::read);

    if (QGuiApplication::clipboard())
        connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &ClipboardBridge::changed);
}

ClipboardBridge::Result ClipboardBridge::receiveFromPhone(const QString &text, const QString &device)
{
    if (text.toUtf8().size() > MaxBytes)
        return Result::TooLarge;

    if (!enabled_())
        return Result::Off;

    if (!QGuiApplication::clipboard())
        return Result::Failed;

    lastReceived_ = hash(text);
    QGuiApplication::clipboard()->setText(text);

    // Dos teléfonos que escriben a la vez publican en el orden en que su texto llegó al portapapeles.
    stream_.publish(QStringLiteral("clipboard"), text, device);

    return Result::Stored;
}

bool ClipboardBridge::writeLocalOnly(const QString &text)
{
    if (!QGuiApplication::clipboard())
        return false;

    lastReceived_ = hash(text);
    QGuiApplication::clipboard()->setText(text);

    return true;
}

QByteArray ClipboardBridge::hash(const QString &text) { return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256); }

void ClipboardBridge::changed()
{
    if (!enabled_())
    {
        // Al encender otra vez, lo que haya entonces en el portapapeles no se manda; y nada de lo copiado se queda en memoria.
        lastReceived_.clear();
        stream_.clear();

        return;
    }

    stream_.prune();
    settle_.start();
}

void ClipboardBridge::read()
{
    if (!enabled_())
        return;

    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();

    // Una copia que el programa marca como privada (gestores de contraseñas) no se comparte.
    if (!mime || !mime->hasText() || mime->hasFormat(QStringLiteral("x-kde-passwordManagerHint")))
        return;

    const QString text = mime->text();

    if (text.isEmpty() || text.toUtf8().size() > MaxBytes)
        return;

    // El eco de lo que acabamos de escribir para un teléfono no se vuelve a mandar.
    if (!lastReceived_.isEmpty() && hash(text) == lastReceived_)
    {
        lastReceived_.clear();

        return;
    }

    lastReceived_.clear();
    stream_.publish(QStringLiteral("clipboard"), text, QString());
}
