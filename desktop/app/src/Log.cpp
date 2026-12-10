

// own
#include <AppPaths.hpp>
#include <Log.hpp>

// qt
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>

// std
#include <cstdio>

namespace
{
    constexpr qint64 MaxLogBytes = 5 * 1024 * 1024;

    QFile logFile;
    QMutex logLock;

    void handler(QtMsgType type, const QMessageLogContext &, const QString &message)
    {
        const char *level = "info";

        switch (type)
        {
        case QtDebugMsg:
            level = "debug";
            break;
        case QtInfoMsg:
            break;
        case QtWarningMsg:
            level = "warn";
            break;
        case QtCriticalMsg:
        case QtFatalMsg:
            level = "error";
            break;
        }

        const QByteArray line = (QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")) + QStringLiteral(" [") + QLatin1String(level) + QStringLiteral("] ") + message + QLatin1Char('\n')).toUtf8();

        QMutexLocker locker(&logLock);

        std::fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
        std::fflush(stderr);

        if (logFile.isOpen())
        {
            logFile.write(line);
            logFile.flush();
        }
    }
} // namespace

void Log::open()
{
    {
        QMutexLocker locker(&logLock);

        const QString path = AppPaths::logPath();

        QDir().mkpath(QFileInfo(path).absolutePath());

        if (QFileInfo(path).size() > MaxLogBytes)
        {
            QFile::remove(path + QStringLiteral(".old"));
            QFile::rename(path, path + QStringLiteral(".old"));
        }

        logFile.setFileName(path);

        if (logFile.open(QIODevice::WriteOnly | QIODevice::Append))
            AppPaths::restrictToOwner(path);
    }

    qInstallMessageHandler(handler);
}
