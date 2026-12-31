#pragma once

#include "core/RingBuffer.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QReadWriteLock>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

namespace emb {

/**
 * Unified Data Bus connecting all I/O transports, decoders, DSP processors,
 * node flows, charts, and dashboard widgets through named Channel URIs.
 *
 * Example URIs:
 *   serial://ttyUSB0/Roll
 *   udp://5000/adc_ch0
 *   tcp://192.168.1.50:9000/temp
 *   mqtt://broker/sensor/imu.ax
 *   sim://demo/sine_1hz
 */
class DataBus : public QObject {
    Q_OBJECT

public:
    explicit DataBus(QObject *parent = nullptr);

    double elapsedSeconds() const;
    void resetClock();

    void publishSample(const QString &channelUri, double timestampSec, double value);
    void publishBatch(const QString &channelUri, const std::vector<SamplePoint> &samples);

    QStringList channelUris() const;
    bool hasChannel(const QString &channelUri) const;
    std::vector<SamplePoint> snapshot(const QString &channelUri,
                                      std::size_t maxPoints = 4000,
                                      double windowSeconds = 0.0) const;
    ChannelStats channelStats(const QString &channelUri) const;

    void clearChannelData(const QString &channelUri);
    void clearAllData();
    void removeAllChannels();

signals:
    void channelAdded(const QString &channelUri);
    void channelsCleared();

private:
    std::shared_ptr<ChannelRingBuffer> getOrCreateChannel(const QString &channelUri, bool &created);

    mutable QReadWriteLock lock_;
    QHash<QString, std::shared_ptr<ChannelRingBuffer>> channels_;
    QElapsedTimer clock_;
};

} // namespace emb
