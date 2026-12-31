#pragma once

#include "decoders/IDecoder.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <cstdint>

namespace emb {

enum class TransportKind {
    Serial,
    TcpClient,
    TcpServer,
    Udp
};

struct TransportConfig {
    QString id;
    QString displayName;
    TransportKind kind = TransportKind::Serial;
    DecoderType decoder = DecoderType::AsciiKvCsv;

    // Serial settings
    QString portName;
    qint32 baudRate = 115200;
    int dataBits = 8;
    int parity = 0;      // 0=None, 2=Even, 3=Odd
    int stopBits = 1;    // 1=One, 2=Two
    int flowControl = 0; // 0=None, 1=RTS/CTS, 2=XON/XOFF
    bool dtr = true;
    bool rts = false;

    // Network settings (TCP / UDP)
    QString host = QStringLiteral("127.0.0.1");
    quint16 remotePort = 5000;
    QString bindAddress = QStringLiteral("0.0.0.0");
    quint16 localPort = 5000;
};

/**
 * Base class for asynchronous event-driven I/O transports.
 * Designed to live on a dedicated worker QThread so I/O never stalls the UI.
 */
class ITransport : public QObject {
    Q_OBJECT

public:
    explicit ITransport(QObject *parent = nullptr) : QObject(parent) {}
    ~ITransport() override = default;

    virtual TransportKind kind() const = 0;
    virtual bool isOpen() const = 0;

public slots:
    virtual void openTransport(const emb::TransportConfig &config) = 0;
    virtual void closeTransport() = 0;
    virtual void sendBytes(const QByteArray &data) = 0;

signals:
    void opened(const QString &summary);
    void closed();
    void errorOccurred(const QString &errorMessage);
    void bytesReceived(const QByteArray &data, const QString &endpoint);
    void bytesSent(qint64 count);
};

} // namespace emb

Q_DECLARE_METATYPE(emb::TransportConfig)
