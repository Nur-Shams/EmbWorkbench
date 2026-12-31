#pragma once

#include "transports/ITransport.h"

#include <QSerialPort>

namespace emb {

class SerialTransport final : public ITransport {
    Q_OBJECT

public:
    explicit SerialTransport(QObject *parent = nullptr);
    ~SerialTransport() override;

    TransportKind kind() const override { return TransportKind::Serial; }
    bool isOpen() const override;

public slots:
    void openTransport(const emb::TransportConfig &config) override;
    void closeTransport() override;
    void sendBytes(const QByteArray &data) override;

private slots:
    void handleReadyRead();
    void handleError(QSerialPort::SerialPortError error);

private:
    QSerialPort *port_ = nullptr;
    QString portName_;
};

} // namespace emb
