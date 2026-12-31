#pragma once

#include "core/DataBus.h"
#include "decoders/IDecoder.h"
#include "transports/ITransport.h"

#include <QHash>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <cstdint>
#include <memory>

namespace emb {

struct TransportSessionInfo {
    QString id;
    QString displayName;
    TransportKind kind = TransportKind::Serial;
    DecoderType decoder = DecoderType::AsciiKvCsv;
    bool active = false;
    QString statusText;
};

struct ThroughputStats {
    std::uint64_t totalRxBytes = 0;
    std::uint64_t totalTxBytes = 0;
    double rxBytesPerSec = 0.0;
    double txBytesPerSec = 0.0;
    int activeConnections = 0;
};

/**
 * Manages concurrent threaded transports (Serial, TCP Client/Server, UDP),
 * decodes incoming frames into the unified DataBus, and tracks I/O metrics.
 */
class TransportManager : public QObject {
    Q_OBJECT

public:
    explicit TransportManager(DataBus *dataBus, QObject *parent = nullptr);
    ~TransportManager() override;

    QString startTransport(const TransportConfig &config);
    void stopTransport(const QString &sessionId);
    void stopAll();
    void sendToTransport(const QString &sessionId, const QByteArray &data);

    QList<TransportSessionInfo> sessions() const;
    ThroughputStats throughputStats() const;

    // Built-in virtual telemetry simulator (raw + filtered + harmonic) for offline testing
    void setSimulatorEnabled(bool enabled);
    bool isSimulatorEnabled() const { return simTimer_->isActive(); }

signals:
    void sessionsChanged();
    void rawDataReceived(const QString &sessionId, const QString &endpoint, const QByteArray &data);
    void rawDataSent(const QString &sessionId, const QByteArray &data);
    void logMessage(const QString &level, const QString &source, const QString &message);
    void throughputUpdated(const emb::ThroughputStats &stats);

private slots:
    void onStatsTick();
    void onSimulatorTick();

private:
    struct ManagedSession {
        TransportConfig config;
        QThread *thread = nullptr;
        ITransport *transport = nullptr;
        std::unique_ptr<IDecoder> decoder;
        bool active = false;
        QString statusText;
    };

    static std::unique_ptr<IDecoder> createDecoder(DecoderType type);
    static QString schemeForKind(TransportKind kind);

    DataBus *dataBus_;
    QHash<QString, std::shared_ptr<ManagedSession>> sessions_;
    int nextSessionNum_ = 1;

    std::atomic<std::uint64_t> totalRxBytes_{0};
    std::atomic<std::uint64_t> totalTxBytes_{0};
    std::uint64_t lastRxBytes_ = 0;
    std::uint64_t lastTxBytes_ = 0;
    ThroughputStats latestStats_;

    QTimer *statsTimer_ = nullptr;
    QTimer *simTimer_ = nullptr;
    double simPhase_ = 0.0;
};

} // namespace emb

Q_DECLARE_METATYPE(emb::ThroughputStats)
