#include "transports/UdpTransport.h"

#include <QNetworkDatagram>

namespace emb {

UdpTransport::UdpTransport(QObject *parent) : ITransport(parent) {}

UdpTransport::~UdpTransport() {
    closeTransport();
}

bool UdpTransport::isOpen() const {
    return socket_ && socket_->state() == QAbstractSocket::BoundState;
}

void UdpTransport::openTransport(const TransportConfig &config) {
    closeTransport();

    socket_ = new QUdpSocket(this);
    targetHost_ = QHostAddress(config.host);
    targetPort_ = config.remotePort;

    const QHostAddress bindAddr = config.bindAddress.isEmpty()
        ? QHostAddress::AnyIPv4
        : QHostAddress(config.bindAddress);

    if (!socket_->bind(bindAddr, config.localPort,
                       QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        const QString err = socket_->errorString();
        delete socket_;
        socket_ = nullptr;
        emit errorOccurred(QStringLiteral("UDP bind failed on port %1: %2").arg(config.localPort).arg(err));
        return;
    }

    connect(socket_, &QUdpSocket::readyRead, this, &UdpTransport::handleReadyRead);
    emit opened(QStringLiteral("UDP :%1 -> %2:%3")
                    .arg(socket_->localPort())
                    .arg(config.host)
                    .arg(config.remotePort));
}

void UdpTransport::closeTransport() {
    if (socket_) {
        socket_->close();
        socket_->deleteLater();
        socket_ = nullptr;
        emit closed();
    }
}

void UdpTransport::sendBytes(const QByteArray &data) {
    if (!socket_ || data.isEmpty() || targetPort_ == 0) return;
    const qint64 w = socket_->writeDatagram(data, targetHost_, targetPort_);
    if (w > 0) {
        emit bytesSent(w);
    }
}

void UdpTransport::handleReadyRead() {
    if (!socket_) return;
    while (socket_->hasPendingDatagrams()) {
        const QNetworkDatagram dgram = socket_->receiveDatagram();
        if (!dgram.data().isEmpty()) {
            const QString peer = QStringLiteral("%1:%2")
                                     .arg(dgram.senderAddress().toString())
                                     .arg(dgram.senderPort());
            emit bytesReceived(dgram.data(), peer);
        }
    }
}

} // namespace emb
