#include "transports/NetworkFinder.h"

#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QTcpSocket>
#include <cstdint>

namespace emb {

namespace {
QString decodeDnsName(const QByteArray &pkt, int &offset, int depth = 0) {
    if (depth > 8 || offset < 0 || offset >= pkt.size()) return {};
    QStringList labels;
    int pos = offset;
    bool jumped = false;

    while (pos < pkt.size()) {
        const auto len = static_cast<std::uint8_t>(pkt[pos]);
        if (len == 0) {
            if (!jumped) offset = pos + 1;
            break;
        }
        if ((len & 0xC0) == 0xC0) {
            if (pos + 1 >= pkt.size()) break;
            const int ptr = ((len & 0x3F) << 8) | static_cast<std::uint8_t>(pkt[pos + 1]);
            if (!jumped) offset = pos + 2;
            int targetOff = ptr;
            const QString rest = decodeDnsName(pkt, targetOff, depth + 1);
            if (!rest.isEmpty()) labels.append(rest);
            jumped = true;
            break;
        }
        ++pos;
        if (pos + len > pkt.size()) break;
        labels.append(QString::fromUtf8(pkt.constData() + pos, len));
        pos += len;
        if (!jumped) offset = pos;
    }
    return labels.join(QLatin1Char('.'));
}

QString guessProtocolFromPort(quint16 port) {
    switch (port) {
    case 1883:
    case 8883: return QStringLiteral("MQTT");
    case 80:
    case 443:
    case 8080: return QStringLiteral("HTTP");
    default: return QStringLiteral("TCP");
    }
}
} // namespace

NetworkFinder::NetworkFinder(QObject *parent) : QObject(parent) {
    qRegisterMetaType<emb::DiscoveredDevice>("emb::DiscoveredDevice");
}

NetworkFinder::~NetworkFinder() {
    stopAllScans();
}

QByteArray NetworkFinder::buildMdnsPtrQuery(const QString &serviceName) {
    QByteArray pkt;
    // Standard DNS header: ID=0, Flags=0, QDCOUNT=1, AN/NS/AR=0
    pkt.append("\x00\x00\x00\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12);

    const QStringList parts = serviceName.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QByteArray utf = part.toUtf8();
        pkt.append(static_cast<char>(utf.size() & 0xFF));
        pkt.append(utf);
    }
    pkt.append('\x00');
    // QTYPE = PTR (12), QCLASS = IN (1)
    pkt.append("\x00\x0C\x00\x01", 4);
    return pkt;
}

QList<DiscoveredDevice> NetworkFinder::parseMdnsResponse(const QByteArray &packet, const QString &senderIp) {
    QList<DiscoveredDevice> out;
    if (packet.size() < 12) return out;

    const auto u16 = [&](int idx) -> std::uint16_t {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint8_t>(packet[idx]) << 8) |
            static_cast<std::uint8_t>(packet[idx + 1]));
    };

    const std::uint16_t qdCount = u16(4);
    const std::uint16_t anCount = u16(6);
    const std::uint16_t arCount = u16(10);
    int offset = 12;

    for (int i = 0; i < qdCount && offset < packet.size(); ++i) {
        decodeDnsName(packet, offset);
        offset += 4;
    }

    QString foundName;
    QString foundIp = senderIp;
    quint16 foundPort = 0;
    QString foundDetails;

    const int rrCount = anCount + arCount;
    for (int i = 0; i < rrCount && offset + 10 <= packet.size(); ++i) {
        const QString rrName = decodeDnsName(packet, offset);
        if (offset + 10 > packet.size()) break;
        const std::uint16_t rtype = u16(offset);
        const std::uint16_t rdLen = u16(offset + 8);
        offset += 10;
        const int rdataStart = offset;
        if (rdataStart + rdLen > packet.size()) break;

        if (rtype == 12) { // PTR
            int ptrOff = rdataStart;
            const QString target = decodeDnsName(packet, ptrOff);
            if (!target.isEmpty()) {
                foundName = target;
            }
        } else if (rtype == 33 && rdLen >= 6) { // SRV
            foundPort = u16(rdataStart + 4);
            int srvOff = rdataStart + 6;
            const QString host = decodeDnsName(packet, srvOff);
            if (foundName.isEmpty()) foundName = rrName;
            if (!host.isEmpty()) foundDetails = QStringLiteral("Host: %1").arg(host);
        } else if (rtype == 1 && rdLen == 4) { // A (IPv4)
            foundIp = QStringLiteral("%1.%2.%3.%4")
                          .arg(static_cast<std::uint8_t>(packet[rdataStart]))
                          .arg(static_cast<std::uint8_t>(packet[rdataStart + 1]))
                          .arg(static_cast<std::uint8_t>(packet[rdataStart + 2]))
                          .arg(static_cast<std::uint8_t>(packet[rdataStart + 3]));
            if (foundName.isEmpty()) foundName = rrName;
        }
        offset = rdataStart + rdLen;
    }

    if (!foundName.isEmpty()) {
        DiscoveredDevice dev;
        dev.source = QStringLiteral("mDNS");
        dev.name = foundName;
        dev.ip = foundIp;
        dev.port = foundPort;
        dev.protocol = foundName.contains(QStringLiteral("_mqtt"), Qt::CaseInsensitive)
                           ? QStringLiteral("MQTT")
                           : (foundPort > 0 ? guessProtocolFromPort(foundPort) : QStringLiteral("TCP"));
        dev.details = foundDetails.isEmpty() ? QStringLiteral("mDNS Service") : foundDetails;
        out.push_back(dev);
    }
    return out;
}

void NetworkFinder::startMdnsBrowse(const QString &serviceType) {
    if (mdnsSocket_) {
        mdnsSocket_->close();
        mdnsSocket_->deleteLater();
        mdnsSocket_ = nullptr;
    }
    if (mdnsTimer_) {
        mdnsTimer_->stop();
        mdnsTimer_->deleteLater();
        mdnsTimer_ = nullptr;
    }

    mdnsSocket_ = new QUdpSocket(this);
    mdnsSocket_->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    connect(mdnsSocket_, &QUdpSocket::readyRead, this, &NetworkFinder::onMdnsReadyRead);

    const QHostAddress mdnsAddr(QStringLiteral("224.0.0.251"));
    const QStringList queries = serviceType.isEmpty()
        ? QStringList{QStringLiteral("_mqtt._tcp.local"),
                      QStringLiteral("_http._tcp.local"),
                      QStringLiteral("_esphomelib._tcp.local"),
                      QStringLiteral("_services._dns-sd._udp.local")}
        : QStringList{serviceType};

    for (const QString &q : queries) {
        mdnsSocket_->writeDatagram(buildMdnsPtrQuery(q), mdnsAddr, 5353);
    }

    mdnsTimer_ = new QTimer(this);
    mdnsTimer_->setSingleShot(true);
    connect(mdnsTimer_, &QTimer::timeout, this, [this]() {
        if (mdnsSocket_) {
            mdnsSocket_->close();
            mdnsSocket_->deleteLater();
            mdnsSocket_ = nullptr;
        }
        emit scanFinished(QStringLiteral("mDNS discovery window complete."));
    });
    mdnsTimer_->start(3000);
}

void NetworkFinder::onMdnsReadyRead() {
    if (!mdnsSocket_) return;
    while (mdnsSocket_->hasPendingDatagrams()) {
        const QNetworkDatagram dgram = mdnsSocket_->receiveDatagram();
        const auto devs = parseMdnsResponse(dgram.data(), dgram.senderAddress().toString());
        for (const auto &d : devs) {
            emit deviceFound(d);
        }
    }
}

void NetworkFinder::sendUdpProbe(const QByteArray &probePayload, quint16 port, int listenTimeoutMs) {
    if (udpProbeSocket_) {
        udpProbeSocket_->close();
        udpProbeSocket_->deleteLater();
        udpProbeSocket_ = nullptr;
    }
    if (udpProbeTimer_) {
        udpProbeTimer_->stop();
        udpProbeTimer_->deleteLater();
        udpProbeTimer_ = nullptr;
    }

    udpProbeSocket_ = new QUdpSocket(this);
    udpProbeSocket_->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    connect(udpProbeSocket_, &QUdpSocket::readyRead, this, &NetworkFinder::onUdpProbeReadyRead);

    // Send on broadcast and on each local interface's broadcast address
    udpProbeSocket_->writeDatagram(probePayload, QHostAddress::Broadcast, port);
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp)) continue;
        for (const auto &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.broadcast().isNull()) {
                udpProbeSocket_->writeDatagram(probePayload, entry.broadcast(), port);
            }
        }
    }

    udpProbeTimer_ = new QTimer(this);
    udpProbeTimer_->setSingleShot(true);
    connect(udpProbeTimer_, &QTimer::timeout, this, [this]() {
        if (udpProbeSocket_) {
            udpProbeSocket_->close();
            udpProbeSocket_->deleteLater();
            udpProbeSocket_ = nullptr;
        }
        emit scanFinished(QStringLiteral("UDP broadcast discovery complete."));
    });
    udpProbeTimer_->start(listenTimeoutMs);
}

void NetworkFinder::onUdpProbeReadyRead() {
    if (!udpProbeSocket_) return;
    while (udpProbeSocket_->hasPendingDatagrams()) {
        const QNetworkDatagram dgram = udpProbeSocket_->receiveDatagram();
        DiscoveredDevice dev;
        dev.source = QStringLiteral("UDP Beacon");
        dev.ip = dgram.senderAddress().toString();
        dev.port = static_cast<quint16>(dgram.senderPort());
        dev.protocol = QStringLiteral("UDP");
        const QString reply = QString::fromUtf8(dgram.data()).trimmed();
        dev.name = reply.left(48).isEmpty() ? QStringLiteral("UDP Node") : reply.left(48);
        dev.details = QStringLiteral("Payload (%1 B): %2").arg(dgram.data().size()).arg(reply.left(80));
        emit deviceFound(dev);
    }
}

void NetworkFinder::startSubnetScan(const QString &subnetPrefix,
                                    const QList<quint16> &ports,
                                    int startHost,
                                    int endHost) {
    stopAllScans();

    scanQueue_.clear();
    const int lo = qBound(1, startHost, 254);
    const int hi = qBound(lo, endHost, 254);

    for (int h = lo; h <= hi; ++h) {
        const QString ip = QStringLiteral("%1.%2").arg(subnetPrefix).arg(h);
        for (quint16 p : ports) {
            scanQueue_.push_back(ScanTarget{ip, p});
        }
    }

    scanTotal_ = scanQueue_.size();
    scanCompleted_ = 0;
    activeProbes_ = 0;
    subnetScanning_ = true;

    if (scanTotal_ == 0) {
        subnetScanning_ = false;
        emit scanFinished(QStringLiteral("Nothing to scan."));
        return;
    }

    emit scanProgress(0, scanTotal_);
    pumpSubnetQueue();
}

void NetworkFinder::pumpSubnetQueue() {
    if (!subnetScanning_) return;

    while (activeProbes_ < maxConcurrentProbes_ && !scanQueue_.isEmpty()) {
        const ScanTarget target = scanQueue_.takeFirst();
        ++activeProbes_;

        auto *sock = new QTcpSocket(this);
        auto *timeout = new QTimer(sock);
        timeout->setSingleShot(true);

        auto finishProbe = [this, sock, timeout](bool open, const ScanTarget &t) {
            if (!sock->property("done").toBool()) {
                sock->setProperty("done", true);
                timeout->stop();
                if (open) {
                    DiscoveredDevice dev;
                    dev.source = QStringLiteral("LAN Scan");
                    dev.name = QStringLiteral("%1:%2").arg(t.ip).arg(t.port);
                    dev.ip = t.ip;
                    dev.port = t.port;
                    dev.protocol = guessProtocolFromPort(t.port);
                    dev.details = QStringLiteral("Open %1 port %2").arg(dev.protocol).arg(t.port);
                    emit deviceFound(dev);
                }
                sock->abort();
                sock->deleteLater();
                --activeProbes_;
                ++scanCompleted_;
                emit scanProgress(scanCompleted_, scanTotal_);

                if (subnetScanning_) {
                    if (!scanQueue_.isEmpty()) {
                        pumpSubnetQueue();
                    } else if (activeProbes_ == 0) {
                        subnetScanning_ = false;
                        emit scanFinished(QStringLiteral("LAN scan complete (%1 probes).").arg(scanTotal_));
                    }
                }
            }
        };

        connect(sock, &QTcpSocket::connected, this, [finishProbe, target]() {
            finishProbe(true, target);
        });
        connect(sock, &QTcpSocket::errorOccurred, this, [finishProbe, target](QAbstractSocket::SocketError) {
            finishProbe(false, target);
        });
        connect(timeout, &QTimer::timeout, this, [finishProbe, target]() {
            finishProbe(false, target);
        });

        timeout->start(250);
        sock->connectToHost(target.ip, target.port);
    }
}

void NetworkFinder::stopAllScans() {
    subnetScanning_ = false;
    scanQueue_.clear();
    if (mdnsTimer_) {
        mdnsTimer_->stop();
        mdnsTimer_->deleteLater();
        mdnsTimer_ = nullptr;
    }
    if (mdnsSocket_) {
        mdnsSocket_->close();
        mdnsSocket_->deleteLater();
        mdnsSocket_ = nullptr;
    }
    if (udpProbeTimer_) {
        udpProbeTimer_->stop();
        udpProbeTimer_->deleteLater();
        udpProbeTimer_ = nullptr;
    }
    if (udpProbeSocket_) {
        udpProbeSocket_->close();
        udpProbeSocket_->deleteLater();
        udpProbeSocket_ = nullptr;
    }
}

bool NetworkFinder::isScanning() const {
    return subnetScanning_ || (mdnsSocket_ != nullptr) || (udpProbeSocket_ != nullptr);
}

} // namespace emb
