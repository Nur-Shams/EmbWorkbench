#pragma once

#include <QByteArray>
#include <QObject>
#include <QSslSocket>
#include <QString>
#include <QTcpSocket>
#include <QTimer>
#include <cstdint>

namespace emb {

struct MqttConnectOptions {
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 1883;
    QString clientId = QStringLiteral("EmbWorkbench_Client");
    QString username;
    QString password;
    quint16 keepAliveSec = 30;
    bool useTls = false;
    bool cleanSession = true;
};

/**
 * Portable, dependency-free Qt 6 MQTT 3.1.1 client over QTcpSocket / QSslSocket.
 * Supports CONNECT/CONNACK, PUBLISH (QoS 0 & 1 + PUBACK), SUBSCRIBE/SUBACK,
 * UNSUBSCRIBE, PINGREQ/PINGRESP, TLS, and username/password authentication.
 */
class MqttClient : public QObject {
    Q_OBJECT

public:
    explicit MqttClient(QObject *parent = nullptr);
    ~MqttClient() override;

    bool isConnected() const { return mqttConnected_; }

    void connectToBroker(const MqttConnectOptions &options);
    void disconnectFromBroker();
    void subscribe(const QString &topicFilter, quint8 qos = 0);
    void unsubscribe(const QString &topicFilter);
    void publish(const QString &topic, const QByteArray &payload, quint8 qos = 0, bool retain = false);

signals:
    void connected();
    void disconnected();
    void errorOccurred(const QString &error);
    void messageReceived(const QString &topic, const QByteArray &payload, quint8 qos, bool retain);
    void subscribed(const QString &topicFilter);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketReadyRead();
    void onSocketError(QAbstractSocket::SocketError);
    void onKeepAliveTick();

private:
    static void appendUtf8String(QByteArray &buf, const QString &str);
    static void appendRemainingLength(QByteArray &buf, int len);
    static bool decodeRemainingLength(const QByteArray &buf, int &lenOut, int &bytesUsed);

    void sendPacket(quint8 headerByte, const QByteArray &body);
    void processIncomingBuffer();
    void handlePacket(quint8 headerByte, const QByteArray &body);
    quint16 nextPacketId();

    QTcpSocket *socket_ = nullptr;
    QTimer *keepAliveTimer_ = nullptr;
    MqttConnectOptions options_;
    QByteArray rxBuffer_;
    bool mqttConnected_ = false;
    quint16 packetIdCounter_ = 1;
};

} // namespace emb
