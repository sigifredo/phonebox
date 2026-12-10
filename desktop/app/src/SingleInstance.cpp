

// own
#include <SingleInstance.hpp>

// qt
#include <QDir>
#include <QLocalSocket>

SingleInstance::SingleInstance(int port, QObject *parent)
    : QObject(parent)
    , lock_(QDir::temp().filePath(QStringLiteral("PhoneBox.Agent.%1.lock").arg(port)))
    , name_(QStringLiteral("PhoneBox.Agent.%1").arg(port))
{
    // Un cerrojo de un proceso que ya no existe se descarta en cuanto se mira.
    lock_.setStaleLockTime(0);
    server_.setSocketOptions(QLocalServer::UserAccessOption);

    connect(&server_, &QLocalServer::newConnection, this, [this]
            {
                while (QLocalSocket *socket = server_.nextPendingConnection())
                {
                    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                    socket->disconnectFromServer();
                    emit activated();
                }
            });
}

bool SingleInstance::acquire(int waitMs)
{
    if (!lock_.tryLock(waitMs))
    {
        notifyRunning();

        return false;
    }

    QLocalServer::removeServer(name_);
    server_.listen(name_);

    return true;
}

void SingleInstance::notifyRunning()
{
    QLocalSocket socket;

    socket.connectToServer(name_);

    if (socket.waitForConnected(500))
        socket.waitForDisconnected(500);
}
