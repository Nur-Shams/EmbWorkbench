#pragma once

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>

namespace emb {

struct DiscoveredDevice {
    QString source;      // "mDNS", "UDP Beacon", "LAN Scan"
    QString name;        // Hostname / service name / banner
    QString ip;
    quint16 port = 0;
    QString protocol;    // "TCP", "UDP", "MQTT", "HTTP"
    QString details;
};

/**
 * Multi-method embedded device Network Finder:
 *   1. mDNS / DNS-SD multicast browser (224.0.0.251:5353)
 *   2. UDP Broadcast discovery beacon with customizable probe payload
 *   3. Bounded async LAN TCP port scanner for embedded ports (23, 80, 1883, 5000, 8883, 9000)
 */
class NetworkFinder : public QObject {
    Q_OBJECT

public:
    explicit NetworkFinder(QObject *parent = nullptr);
    ~NetworkFinder() override;

    void startMdnsBrowse(const QString &serviceType = QStringLiteral("_services._dns-sd._udp.local"));
    void sendUdpProbe(const QByteArray &probePayload, quint16 port, int listenTimeoutMs = 2500);
    void startSubnetScan(const QString &subnetPrefix, const QList<quint16> &ports, int startHost = 1, int endHost = 254);
    void stopAllScans();

    bool isScanning() const;

    // Exposed for unit testing DNS-SD response parsing
    static QByteArray buildMdnsPtrQuery(const QString &serviceName);
    static QList<DiscoveredDevice> parseMdnsResponse(const QByteArray &packet, const QString &senderIp);

signals:
    void deviceFound(const emb::DiscoveredDevice &device);
    void scanProgress(int completed, int total);
    void scanFinished(const QString &summary);

private slots:
    void onMdnsReadyRead();
    void onUdpProbeReadyRead();
    void pumpSubnetQueue();

private:
    struct ScanTarget {
        QString ip;
        quint16 port = 0;
    };

    QUdpSocket *mdnsSocket_ = nullptr;
    QTimer *mdnsTimer_ = nullptr;

    QUdpSocket *udpProbeSocket_ = nullptr;
    QTimer *udpProbeTimer_ = nullptr;

    QList<ScanTarget> scanQueue_;
    int scanTotal_ = 0;
    int scanCompleted_ = 0;
    int activeProbes_ = 0;
    int maxConcurrentProbes_ = 32;
    bool subnetScanning_ = false;
};

} // namespace emb

Q_DECLARE_METATYPE(emb::DiscoveredDevice)
