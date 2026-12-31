#pragma once

#include "transports/ITransport.h"

#include <QList>
#include <QTcpServer>
#include <QTcpSocket>

namespace emb {

class TcpTransport final : public ITransport {
    Q_OBJECT

public:
    explicit TcpTransport(TransportKind mode, QObject *parent = nullptr);
    ~TcpTransport() override;

    TransportKind kind() const override { return mode_; }
    bool isOpen() const override;

public slots:
    void openTransport(const emb::TransportConfig &config) override;
    void closeTransport() override;
    void sendBytes(const QByteArray &data) override;

private slots:
    void handleClientConnected();
    void handleClientDisconnected();
    void handleClientReadyRead();
    void handleClientError(QAbstractSocket::SocketError error);
    void handleNewServerConnection();

private:
    TransportKind mode_;
    QTcpSocket *clientSocket_ = nullptr;
    QTcpServer *server_ = nullptr;
    QList<QTcpSocket *> serverClients_;
    QString endpointLabel_;
};

} // namespace emb
