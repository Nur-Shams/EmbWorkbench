#include "core/DataBus.h"

#include <QReadLocker>
#include <QWriteLocker>

namespace emb {

DataBus::DataBus(QObject *parent) : QObject(parent) {
    clock_.start();
}

double DataBus::elapsedSeconds() const {
    return static_cast<double>(clock_.nsecsElapsed()) * 1e-9;
}

void DataBus::resetClock() {
    clock_.restart();
}

std::shared_ptr<ChannelRingBuffer> DataBus::getOrCreateChannel(const QString &channelUri, bool &created) {
    created = false;
    {
        QReadLocker rlock(&lock_);
        auto it = channels_.constFind(channelUri);
        if (it != channels_.constEnd()) {
            return it.value();
        }
    }
    {
        QWriteLocker wlock(&lock_);
        auto it = channels_.constFind(channelUri);
        if (it != channels_.constEnd()) {
            return it.value();
        }
        auto buf = std::make_shared<ChannelRingBuffer>(200'000);
        channels_.insert(channelUri, buf);
        created = true;
        return buf;
    }
}

void DataBus::publishSample(const QString &channelUri, double timestampSec, double value) {
    bool created = false;
    auto buf = getOrCreateChannel(channelUri, created);
    buf->push(timestampSec, value);
    if (created) {
        emit channelAdded(channelUri);
    }
}

void DataBus::publishBatch(const QString &channelUri, const std::vector<SamplePoint> &samples) {
    if (samples.empty()) return;
    bool created = false;
    auto buf = getOrCreateChannel(channelUri, created);
    buf->pushBatch(samples);
    if (created) {
        emit channelAdded(channelUri);
    }
}

QStringList DataBus::channelUris() const {
    QReadLocker rlock(&lock_);
    auto keys = channels_.keys();
    keys.sort();
    return keys;
}

bool DataBus::hasChannel(const QString &channelUri) const {
    QReadLocker rlock(&lock_);
    return channels_.contains(channelUri);
}

std::vector<SamplePoint> DataBus::snapshot(const QString &channelUri,
                                           std::size_t maxPoints,
                                           double windowSeconds) const {
    std::shared_ptr<ChannelRingBuffer> buf;
    {
        QReadLocker rlock(&lock_);
        buf = channels_.value(channelUri);
    }
    if (!buf) return {};
    return buf->snapshot(maxPoints, windowSeconds);
}

ChannelStats DataBus::channelStats(const QString &channelUri) const {
    std::shared_ptr<ChannelRingBuffer> buf;
    {
        QReadLocker rlock(&lock_);
        buf = channels_.value(channelUri);
    }
    if (!buf) return {};
    return buf->stats();
}

void DataBus::clearChannelData(const QString &channelUri) {
    std::shared_ptr<ChannelRingBuffer> buf;
    {
        QReadLocker rlock(&lock_);
        buf = channels_.value(channelUri);
    }
    if (buf) {
        buf->clear();
    }
}

void DataBus::clearAllData() {
    QReadLocker rlock(&lock_);
    for (auto it = channels_.cbegin(); it != channels_.cend(); ++it) {
        it.value()->clear();
    }
}

void DataBus::removeAllChannels() {
    {
        QWriteLocker wlock(&lock_);
        channels_.clear();
    }
    emit channelsCleared();
}

} // namespace emb
