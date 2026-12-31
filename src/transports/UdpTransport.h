#pragma once

#include "transports/ITransport.h"

#include <QHostAddress>
#include <QUdpSocket>

namespace emb {

class UdpTransport final : public ITransport {
    Q_OBJECT

public:
    explicit UdpTransport(QObject *parent = nullptr);
    ~UdpTransport() override;

    TransportKind kind() const override { return TransportKind::Udp; }
    bool isOpen() const override;

public slots:
    void openTransport(const emb::TransportConfig &config) override;
    void closeTransport() override;
    void sendBytes(const QByteArray &data) override;

private slots:
    void handleReadyRead();

private:
    QUdpSocket *socket_ = nullptr;
    QHostAddress targetHost_;
    quint16 targetPort_ = 0;
};

} // namespace emb
