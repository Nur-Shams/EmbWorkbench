#include "transports/TransportManager.h"

#include "decoders/AsciiKvDecoder.h"
#include "decoders/BinaryFrameDecoder.h"
#include "decoders/JsonDecoder.h"
#include "transports/SerialTransport.h"
#include "transports/TcpTransport.h"
#include "transports/UdpTransport.h"

#include <QMetaObject>
#include <cmath>
#include <numbers>

namespace emb {

TransportManager::TransportManager(DataBus *dataBus, QObject *parent)
    : QObject(parent), dataBus_(dataBus) {
    qRegisterMetaType<emb::TransportConfig>("emb::TransportConfig");
    qRegisterMetaType<emb::ThroughputStats>("emb::ThroughputStats");

    statsTimer_ = new QTimer(this);
    statsTimer_->setInterval(500);
    connect(statsTimer_, &QTimer::timeout, this, &TransportManager::onStatsTick);
    statsTimer_->start();

    simTimer_ = new QTimer(this);
    simTimer_->setTimerType(Qt::PreciseTimer);
    simTimer_->setInterval(10); // 100 Hz ticks, 2 samples/tick = smooth 200 Hz telemetry
    connect(simTimer_, &QTimer::timeout, this, &TransportManager::onSimulatorTick);
}

TransportManager::~TransportManager() {
    stopAll();
}

std::unique_ptr<IDecoder> TransportManager::createDecoder(DecoderType type) {
    switch (type) {
    case DecoderType::JsonLines:
        return std::make_unique<JsonDecoder>();
    case DecoderType::BinaryFrame:
        return std::make_unique<BinaryFrameDecoder>();
    case DecoderType::AsciiKvCsv:
    default:
        return std::make_unique<AsciiKvDecoder>();
    }
}

QString TransportManager::schemeForKind(TransportKind kind) {
    switch (kind) {
    case TransportKind::Serial: return QStringLiteral("serial");
    case TransportKind::TcpClient: return QStringLiteral("tcp");
    case TransportKind::TcpServer: return QStringLiteral("tcpsrv");
    case TransportKind::Udp: return QStringLiteral("udp");
    }
    return QStringLiteral("io");
}

QString TransportManager::startTransport(const TransportConfig &inputConfig) {
    TransportConfig cfg = inputConfig;
    if (cfg.id.isEmpty()) {
        cfg.id = QStringLiteral("%1_%2").arg(schemeForKind(cfg.kind)).arg(nextSessionNum_++);
    }
    if (cfg.displayName.isEmpty()) {
        if (cfg.kind == TransportKind::Serial) {
            cfg.displayName = QStringLiteral("%1 (%2)").arg(cfg.portName).arg(cfg.baudRate);
        } else if (cfg.kind == TransportKind::TcpClient) {
            cfg.displayName = QStringLiteral("TCP %1:%2").arg(cfg.host).arg(cfg.remotePort);
        } else if (cfg.kind == TransportKind::TcpServer) {
            cfg.displayName = QStringLiteral("TCP Server :%1").arg(cfg.localPort);
        } else {
            cfg.displayName = QStringLiteral("UDP :%1").arg(cfg.localPort);
        }
    }

    stopTransport(cfg.id);

    auto session = std::make_shared<ManagedSession>();
    session->config = cfg;
    session->decoder = createDecoder(cfg.decoder);
    session->statusText = QStringLiteral("Connecting...");

    auto *thread = new QThread(this);
    ITransport *transport = nullptr;
    switch (cfg.kind) {
    case TransportKind::Serial:
        transport = new SerialTransport();
        break;
    case TransportKind::TcpClient:
    case TransportKind::TcpServer:
        transport = new TcpTransport(cfg.kind);
        break;
    case TransportKind::Udp:
        transport = new UdpTransport();
        break;
    }

    transport->moveToThread(thread);
    connect(thread, &QThread::finished, transport, &QObject::deleteLater);

    const QString sid = cfg.id;
    const QString uriPrefix = QStringLiteral("%1://%2/").arg(schemeForKind(cfg.kind), sid);

    connect(transport, &ITransport::opened, this, [this, sid](const QString &summary) {
        if (auto s = sessions_.value(sid)) {
            s->active = true;
            s->statusText = summary;
            emit logMessage(QStringLiteral("INFO"), sid, QStringLiteral("Connected: %1").arg(summary));
            emit sessionsChanged();
        }
    });

    connect(transport, &ITransport::closed, this, [this, sid]() {
        if (auto s = sessions_.value(sid)) {
            s->active = false;
            s->statusText = QStringLiteral("Closed");
            emit logMessage(QStringLiteral("INFO"), sid, QStringLiteral("Disconnected"));
            emit sessionsChanged();
        }
    });

    connect(transport, &ITransport::errorOccurred, this, [this, sid](const QString &err) {
        if (auto s = sessions_.value(sid)) {
            s->statusText = err;
            emit logMessage(QStringLiteral("ERROR"), sid, err);
            emit sessionsChanged();
        }
    });

    connect(transport, &ITransport::bytesSent, this, [this](qint64 count) {
        if (count > 0) {
            totalTxBytes_.fetch_add(static_cast<std::uint64_t>(count), std::memory_order_relaxed);
        }
    });

    connect(transport, &ITransport::bytesReceived, this,
            [this, sid, uriPrefix](const QByteArray &data, const QString &endpoint) {
                totalRxBytes_.fetch_add(static_cast<std::uint64_t>(data.size()), std::memory_order_relaxed);

                if (auto s = sessions_.value(sid)) {
                    const double ts = dataBus_->elapsedSeconds();
                    const auto samples = s->decoder->feed(data, ts);
                    for (const auto &sample : samples) {
                        dataBus_->publishSample(uriPrefix + sample.label, sample.timestampSec, sample.value);
                    }
                }
                emit rawDataReceived(sid, endpoint, data);
            });

    session->thread = thread;
    session->transport = transport;
    sessions_.insert(sid, session);

    thread->start();
    QMetaObject::invokeMethod(transport, "openTransport", Qt::QueuedConnection,
                              Q_ARG(emb::TransportConfig, cfg));

    emit sessionsChanged();
    return sid;
}

void TransportManager::stopTransport(const QString &sessionId) {
    auto session = sessions_.take(sessionId);
    if (!session) return;

    if (session->transport && session->thread && session->thread->isRunning()) {
        QMetaObject::invokeMethod(session->transport, "closeTransport", Qt::BlockingQueuedConnection);
        session->thread->quit();
        session->thread->wait(1500);
    }
    if (session->thread) {
        session->thread->deleteLater();
    }
    emit sessionsChanged();
}

void TransportManager::stopAll() {
    const auto ids = sessions_.keys();
    for (const QString &id : ids) {
        stopTransport(id);
    }
}

void TransportManager::sendToTransport(const QString &sessionId, const QByteArray &data) {
    auto session = sessions_.value(sessionId);
    if (!session || !session->transport || data.isEmpty()) return;

    QMetaObject::invokeMethod(session->transport, "sendBytes", Qt::QueuedConnection,
                              Q_ARG(QByteArray, data));
    emit rawDataSent(sessionId, data);
}

QList<TransportSessionInfo> TransportManager::sessions() const {
    QList<TransportSessionInfo> list;
    list.reserve(sessions_.size());
    for (auto it = sessions_.constBegin(); it != sessions_.constEnd(); ++it) {
        const auto &s = it.value();
        list.push_back(TransportSessionInfo{
            s->config.id,
            s->config.displayName,
            s->config.kind,
            s->config.decoder,
            s->active,
            s->statusText
        });
    }
    return list;
}

ThroughputStats TransportManager::throughputStats() const {
    return latestStats_;
}

void TransportManager::setSimulatorEnabled(bool enabled) {
    if (enabled && !simTimer_->isActive()) {
        simTimer_->start();
        emit logMessage(QStringLiteral("INFO"), QStringLiteral("simulator"),
                        QStringLiteral("Virtual embedded signal generator started (200 Hz, 3 channels)"));
    } else if (!enabled && simTimer_->isActive()) {
        simTimer_->stop();
        emit logMessage(QStringLiteral("INFO"), QStringLiteral("simulator"),
                        QStringLiteral("Virtual embedded signal generator stopped"));
    }
}

void TransportManager::onStatsTick() {
    const std::uint64_t rx = totalRxBytes_.load(std::memory_order_relaxed);
    const std::uint64_t tx = totalTxBytes_.load(std::memory_order_relaxed);

    int activeCount = 0;
    for (auto it = sessions_.constBegin(); it != sessions_.constEnd(); ++it) {
        if (it.value()->active) ++activeCount;
    }

    latestStats_.totalRxBytes = rx;
    latestStats_.totalTxBytes = tx;
    latestStats_.rxBytesPerSec = static_cast<double>(rx - lastRxBytes_) * 2.0; // 500 ms interval
    latestStats_.txBytesPerSec = static_cast<double>(tx - lastTxBytes_) * 2.0;
    latestStats_.activeConnections = activeCount;

    lastRxBytes_ = rx;
    lastTxBytes_ = tx;
    emit throughputUpdated(latestStats_);
}

void TransportManager::onSimulatorTick() {
    const double baseTs = dataBus_->elapsedSeconds();
    constexpr double dt = 0.005; // 200 Hz
    std::vector<SamplePoint> rawBatch;
    std::vector<SamplePoint> filteredBatch;
    std::vector<SamplePoint> residualBatch;
    rawBatch.reserve(2);
    filteredBatch.reserve(2);
    residualBatch.reserve(2);

    for (int i = 0; i < 2; ++i) {
        const double t = baseTs - (1 - i) * dt;
        const double clean = std::sin(2.0 * std::numbers::pi * 1.2 * simPhase_);
        const double noise = 0.28 * std::sin(2.0 * std::numbers::pi * 18.5 * simPhase_)
                           + 0.14 * std::cos(2.0 * std::numbers::pi * 43.0 * simPhase_);
        const double raw = clean + noise;
        rawBatch.push_back(SamplePoint{t, raw});
        filteredBatch.push_back(SamplePoint{t, clean});
        residualBatch.push_back(SamplePoint{t, raw - clean});
        simPhase_ += dt;
    }

    dataBus_->publishBatch(QStringLiteral("sim://mcu/adc_raw"), rawBatch);
    dataBus_->publishBatch(QStringLiteral("sim://mcu/fir_filtered"), filteredBatch);
    dataBus_->publishBatch(QStringLiteral("sim://mcu/noise_residual"), residualBatch);
}

} // namespace emb
