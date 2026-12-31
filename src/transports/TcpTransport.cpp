#include "transports/TcpTransport.h"

#include <QHostAddress>

namespace emb {

TcpTransport::TcpTransport(TransportKind mode, QObject *parent)
    : ITransport(parent), mode_(mode) {}

TcpTransport::~TcpTransport() {
    closeTransport();
}

bool TcpTransport::isOpen() const {
    if (mode_ == TransportKind::TcpServer) {
        return server_ && server_->isListening();
    }
    return clientSocket_ && clientSocket_->state() == QAbstractSocket::ConnectedState;
}

void TcpTransport::openTransport(const TransportConfig &config) {
    closeTransport();
    mode_ = config.kind;

    if (mode_ == TransportKind::TcpServer) {
        server_ = new QTcpServer(this);
        connect(server_, &QTcpServer::newConnection, this, &TcpTransport::handleNewServerConnection);

        const QHostAddress bindAddr = config.bindAddress.isEmpty()
            ? QHostAddress::Any
            : QHostAddress(config.bindAddress);

        if (!server_->listen(bindAddr, config.localPort)) {
            const QString err = server_->errorString();
            delete server_;
            server_ = nullptr;
            emit errorOccurred(QStringLiteral("TCP Server listen failed: %1").arg(err));
            return;
        }
        endpointLabel_ = QStringLiteral("%1:%2").arg(server_->serverAddress().toString()).arg(server_->serverPort());
        emit opened(QStringLiteral("TCP Server listening on %1").arg(endpointLabel_));
        return;
    }

    clientSocket_ = new QTcpSocket(this);
    endpointLabel_ = QStringLiteral("%1:%2").arg(config.host).arg(config.remotePort);
    connect(clientSocket_, &QTcpSocket::connected, this, &TcpTransport::handleClientConnected);
    connect(clientSocket_, &QTcpSocket::disconnected, this, &TcpTransport::handleClientDisconnected);
    connect(clientSocket_, &QTcpSocket::readyRead, this, &TcpTransport::handleClientReadyRead);
    connect(clientSocket_, &QTcpSocket::errorOccurred, this, &TcpTransport::handleClientError);

    clientSocket_->connectToHost(config.host, config.remotePort);
}

void TcpTransport::closeTransport() {
    bool wasActive = false;

    if (clientSocket_) {
        wasActive = true;
        clientSocket_->disconnect(this);
        clientSocket_->abort();
        clientSocket_->deleteLater();
        clientSocket_ = nullptr;
    }

    for (QTcpSocket *sock : serverClients_) {
        sock->disconnect(this);
        sock->abort();
        sock->deleteLater();
    }
    serverClients_.clear();

    if (server_) {
        wasActive = true;
        server_->close();
        server_->deleteLater();
        server_ = nullptr;
    }

    if (wasActive) {
        emit closed();
    }
}

void TcpTransport::sendBytes(const QByteArray &data) {
    if (data.isEmpty()) return;

    if (mode_ == TransportKind::TcpServer) {
        qint64 totalWritten = 0;
        for (QTcpSocket *sock : serverClients_) {
            if (sock->state() == QAbstractSocket::ConnectedState) {
                const qint64 w = sock->write(data);
                if (w > 0) totalWritten += w;
            }
        }
        if (totalWritten > 0) {
            emit bytesSent(totalWritten);
        }
        return;
    }

    if (clientSocket_ && clientSocket_->state() == QAbstractSocket::ConnectedState) {
        const qint64 w = clientSocket_->write(data);
        if (w > 0) {
            emit bytesSent(w);
        }
    }
}

void TcpTransport::handleClientConnected() {
    emit opened(QStringLiteral("TCP Client %1").arg(endpointLabel_));
}

void TcpTransport::handleClientDisconnected() {
    emit closed();
}

void TcpTransport::handleClientReadyRead() {
    if (!clientSocket_) return;
    const QByteArray data = clientSocket_->readAll();
    if (!data.isEmpty()) {
        emit bytesReceived(data, endpointLabel_);
    }
}

void TcpTransport::handleClientError(QAbstractSocket::SocketError) {
    if (!clientSocket_) return;
    emit errorOccurred(QStringLiteral("TCP Client error (%1): %2").arg(endpointLabel_, clientSocket_->errorString()));
}

void TcpTransport::handleNewServerConnection() {
    if (!server_) return;
    while (server_->hasPendingConnections()) {
        QTcpSocket *sock = server_->nextPendingConnection();
        serverClients_.append(sock);
        const QString peer = QStringLiteral("%1:%2").arg(sock->peerAddress().toString()).arg(sock->peerPort());

        connect(sock, &QTcpSocket::readyRead, this, [this, sock, peer]() {
            const QByteArray data = sock->readAll();
            if (!data.isEmpty()) {
                emit bytesReceived(data, peer);
            }
        });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock]() {
            serverClients_.removeAll(sock);
            sock->deleteLater();
        });
    }
}

} // namespace emb
