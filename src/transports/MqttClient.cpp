#include "transports/MqttClient.h"

namespace emb {

MqttClient::MqttClient(QObject *parent) : QObject(parent) {
    keepAliveTimer_ = new QTimer(this);
    connect(keepAliveTimer_, &QTimer::timeout, this, &MqttClient::onKeepAliveTick);
}

MqttClient::~MqttClient() {
    disconnectFromBroker();
}

void MqttClient::appendUtf8String(QByteArray &buf, const QString &str) {
    const QByteArray utf = str.toUtf8();
    const quint16 len = static_cast<quint16>(utf.size());
    buf.append(static_cast<char>((len >> 8) & 0xFF));
    buf.append(static_cast<char>(len & 0xFF));
    buf.append(utf);
}

void MqttClient::appendRemainingLength(QByteArray &buf, int len) {
    do {
        quint8 encodedByte = static_cast<quint8>(len % 128);
        len /= 128;
        if (len > 0) encodedByte |= 0x80;
        buf.append(static_cast<char>(encodedByte));
    } while (len > 0);
}

bool MqttClient::decodeRemainingLength(const QByteArray &buf, int &lenOut, int &bytesUsed) {
    int multiplier = 1;
    int value = 0;
    bytesUsed = 0;
    for (int i = 1; i < buf.size() && i <= 4; ++i) {
        const quint8 b = static_cast<quint8>(buf.at(i));
        value += (b & 0x7F) * multiplier;
        ++bytesUsed;
        if ((b & 0x80) == 0) {
            lenOut = value;
            return true;
        }
        multiplier *= 128;
    }
    return false;
}

quint16 MqttClient::nextPacketId() {
    quint16 id = packetIdCounter_++;
    if (packetIdCounter_ == 0) packetIdCounter_ = 1;
    return id;
}

void MqttClient::sendPacket(quint8 headerByte, const QByteArray &body) {
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState) return;
    QByteArray pkt;
    pkt.reserve(5 + body.size());
    pkt.append(static_cast<char>(headerByte));
    appendRemainingLength(pkt, body.size());
    pkt.append(body);
    socket_->write(pkt);
}

void MqttClient::connectToBroker(const MqttConnectOptions &options) {
    disconnectFromBroker();
    options_ = options;
    rxBuffer_.clear();

    if (options_.useTls) {
        auto *ssl = new QSslSocket(this);
        socket_ = ssl;
        connect(ssl, &QSslSocket::encrypted, this, &MqttClient::onSocketConnected);
        connect(ssl, &QAbstractSocket::disconnected, this, &MqttClient::onSocketDisconnected);
        connect(ssl, &QIODevice::readyRead, this, &MqttClient::onSocketReadyRead);
        connect(ssl, &QAbstractSocket::errorOccurred, this, &MqttClient::onSocketError);
        ssl->connectToHostEncrypted(options_.host, options_.port);
    } else {
        socket_ = new QTcpSocket(this);
        connect(socket_, &QTcpSocket::connected, this, &MqttClient::onSocketConnected);
        connect(socket_, &QTcpSocket::disconnected, this, &MqttClient::onSocketDisconnected);
        connect(socket_, &QIODevice::readyRead, this, &MqttClient::onSocketReadyRead);
        connect(socket_, &QAbstractSocket::errorOccurred, this, &MqttClient::onSocketError);
        socket_->connectToHost(options_.host, options_.port);
    }
}

void MqttClient::disconnectFromBroker() {
    keepAliveTimer_->stop();
    if (socket_) {
        if (mqttConnected_) {
            sendPacket(0xE0, QByteArray()); // DISCONNECT
            socket_->flush();
        }
        mqttConnected_ = false;
        socket_->disconnect(this);
        socket_->abort();
        socket_->deleteLater();
        socket_ = nullptr;
        emit disconnected();
    }
}

void MqttClient::onSocketConnected() {
    QByteArray body;
    appendUtf8String(body, QStringLiteral("MQTT")); // Protocol Name
    body.append(static_cast<char>(0x04));           // Protocol Level 4 = MQTT 3.1.1

    quint8 connectFlags = 0;
    if (options_.cleanSession) connectFlags |= 0x02;
    if (!options_.username.isEmpty()) connectFlags |= 0x80;
    if (!options_.password.isEmpty()) connectFlags |= 0x40;
    body.append(static_cast<char>(connectFlags));

    body.append(static_cast<char>((options_.keepAliveSec >> 8) & 0xFF));
    body.append(static_cast<char>(options_.keepAliveSec & 0xFF));

    appendUtf8String(body, options_.clientId.isEmpty() ? QStringLiteral("EmbWorkbench") : options_.clientId);
    if (!options_.username.isEmpty()) appendUtf8String(body, options_.username);
    if (!options_.password.isEmpty()) appendUtf8String(body, options_.password);

    sendPacket(0x10, body); // CONNECT
}

void MqttClient::onSocketDisconnected() {
    keepAliveTimer_->stop();
    const bool was = mqttConnected_;
    mqttConnected_ = false;
    if (was) emit disconnected();
}

void MqttClient::onSocketError(QAbstractSocket::SocketError) {
    if (!socket_) return;
    emit errorOccurred(socket_->errorString());
}

void MqttClient::onKeepAliveTick() {
    if (mqttConnected_) {
        sendPacket(0xC0, QByteArray()); // PINGREQ
    }
}

void MqttClient::subscribe(const QString &topicFilter, quint8 qos) {
    if (!mqttConnected_ || topicFilter.isEmpty()) return;
    QByteArray body;
    const quint16 pid = nextPacketId();
    body.append(static_cast<char>((pid >> 8) & 0xFF));
    body.append(static_cast<char>(pid & 0xFF));
    appendUtf8String(body, topicFilter);
    body.append(static_cast<char>(qos & 0x03));
    sendPacket(0x82, body); // SUBSCRIBE
    emit subscribed(topicFilter);
}

void MqttClient::unsubscribe(const QString &topicFilter) {
    if (!mqttConnected_ || topicFilter.isEmpty()) return;
    QByteArray body;
    const quint16 pid = nextPacketId();
    body.append(static_cast<char>((pid >> 8) & 0xFF));
    body.append(static_cast<char>(pid & 0xFF));
    appendUtf8String(body, topicFilter);
    sendPacket(0xA2, body); // UNSUBSCRIBE
}

void MqttClient::publish(const QString &topic, const QByteArray &payload, quint8 qos, bool retain) {
    if (!mqttConnected_ || topic.isEmpty()) return;
    const quint8 header = static_cast<quint8>(0x30 | ((qos & 0x03) << 1) | (retain ? 0x01 : 0x00));
    QByteArray body;
    appendUtf8String(body, topic);
    if (qos > 0) {
        const quint16 pid = nextPacketId();
        body.append(static_cast<char>((pid >> 8) & 0xFF));
        body.append(static_cast<char>(pid & 0xFF));
    }
    body.append(payload);
    sendPacket(header, body);
}

void MqttClient::onSocketReadyRead() {
    if (!socket_) return;
    rxBuffer_.append(socket_->readAll());
    processIncomingBuffer();
}

void MqttClient::processIncomingBuffer() {
    while (rxBuffer_.size() >= 2) {
        int remLen = 0;
        int lenBytes = 0;
        if (!decodeRemainingLength(rxBuffer_, remLen, lenBytes)) {
            if (rxBuffer_.size() > 5) rxBuffer_.clear();
            return;
        }
        const int totalLen = 1 + lenBytes + remLen;
        if (rxBuffer_.size() < totalLen) return;

        const quint8 header = static_cast<quint8>(rxBuffer_.at(0));
        const QByteArray body = rxBuffer_.mid(1 + lenBytes, remLen);
        rxBuffer_.remove(0, totalLen);
        handlePacket(header, body);
    }
}

void MqttClient::handlePacket(quint8 headerByte, const QByteArray &body) {
    const quint8 pktType = (headerByte >> 4) & 0x0F;

    if (pktType == 2 && body.size() >= 2) { // CONNACK
        const quint8 returnCode = static_cast<quint8>(body.at(1));
        if (returnCode == 0) {
            mqttConnected_ = true;
            const int kaMs = qMax(5000, static_cast<int>(options_.keepAliveSec) * 750);
            keepAliveTimer_->start(kaMs);
            emit connected();
        } else {
            emit errorOccurred(QStringLiteral("MQTT CONNACK refused (code %1)").arg(returnCode));
            disconnectFromBroker();
        }
    } else if (pktType == 3 && body.size() >= 2) { // PUBLISH
        const quint8 qos = (headerByte >> 1) & 0x03;
        const bool retain = (headerByte & 0x01) != 0;
        const quint16 topicLen = static_cast<quint16>(
            (static_cast<quint8>(body.at(0)) << 8) | static_cast<quint8>(body.at(1)));
        int pos = 2;
        if (pos + topicLen > body.size()) return;
        const QString topic = QString::fromUtf8(body.constData() + pos, topicLen);
        pos += topicLen;

        if (qos > 0) {
            if (pos + 2 > body.size()) return;
            const quint16 pid = static_cast<quint16>(
                (static_cast<quint8>(body.at(pos)) << 8) | static_cast<quint8>(body.at(pos + 1)));
            pos += 2;
            if (qos == 1) {
                QByteArray ack;
                ack.append(static_cast<char>((pid >> 8) & 0xFF));
                ack.append(static_cast<char>(pid & 0xFF));
                sendPacket(0x40, ack); // PUBACK
            }
        }
        const QByteArray payload = body.mid(pos);
        emit messageReceived(topic, payload, qos, retain);
    }
    // SUBACK (9), PUBACK (4), PINGRESP (13) acknowledged silently
}

} // namespace emb
