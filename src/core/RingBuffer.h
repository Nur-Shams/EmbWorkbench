#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <limits>
#include <mutex>
#include <vector>

namespace emb {

/**
 * Lock-free Single-Producer Single-Consumer ring buffer for high-rate streams.
 * Capacity must be a power of two.
 */
template <typename T, std::size_t Capacity>
class SpscRingBuffer {
    static_assert((Capacity & (Capacity - 1)) == 0 && Capacity >= 2,
                  "Capacity must be a power of two >= 2");

public:
    bool push(const T &item) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto next = (head + 1) & kMask;
        if (next == tail_.load(std::memory_order_acquire)) {
            return false; // full
        }
        buffer_[head] = item;
        head_.store(next, std::memory_order_release);
        return true;
    }

    bool pop(T &out) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return false; // empty
        }
        out = buffer_[tail];
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    std::size_t size() const noexcept {
        const auto head = head_.load(std::memory_order_acquire);
        const auto tail = tail_.load(std::memory_order_acquire);
        return (head - tail) & kMask;
    }

    void clear() noexcept {
        tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;
    std::array<T, Capacity> buffer_{};
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

struct SamplePoint {
    double timestampSec = 0.0;
    double value = 0.0;
};

struct ChannelStats {
    std::uint64_t totalSamples = 0;
    std::size_t bufferedSamples = 0;
    double latestValue = 0.0;
    double latestTimestampSec = 0.0;
    double minValue = 0.0;
    double maxValue = 0.0;
    double sampleRateHz = 0.0;
};

/**
 * Thread-safe bounded circular buffer for time-series signal channels.
 * Supports fast append from worker threads and min-max decimated snapshots for 60 FPS plotting.
 */
class ChannelRingBuffer {
public:
    explicit ChannelRingBuffer(std::size_t capacity = 200'000)
        : capacity_(std::max<std::size_t>(64, capacity)), data_(capacity_) {}

    void push(double timestampSec, double value) {
        std::scoped_lock lock(mutex_);
        pushUnlocked(timestampSec, value);
    }

    void pushBatch(const std::vector<SamplePoint> &samples) {
        if (samples.empty()) return;
        std::scoped_lock lock(mutex_);
        for (const auto &s : samples) {
            pushUnlocked(s.timestampSec, s.value);
        }
    }

    void clear() {
        std::scoped_lock lock(mutex_);
        writeIndex_ = 0;
        count_ = 0;
        totalSamples_ = 0;
        minVal_ = std::numeric_limits<double>::max();
        maxVal_ = std::numeric_limits<double>::lowest();
        latestValue_ = 0.0;
        latestTimestamp_ = 0.0;
        rateWindowStartTs_ = 0.0;
        rateWindowSamples_ = 0;
        estimatedRateHz_ = 0.0;
    }

    /**
     * Copies points from the ring buffer, applying min-max bucket decimation if count > maxPoints.
     * Preserves peaks/transients cleanly when rendering high-rate embedded signals.
     */
    std::vector<SamplePoint> snapshot(std::size_t maxPoints = 4000, double windowSeconds = 0.0) const {
        std::scoped_lock lock(mutex_);
        if (count_ == 0) return {};

        const std::size_t oldest = (count_ == capacity_) ? writeIndex_ : 0;

        // Determine start offset when a trailing time window is requested
        std::size_t startOffset = 0;
        if (windowSeconds > 0.0) {
            const double cutoff = latestTimestamp_ - windowSeconds;
            // Binary search within [0, count_) for first sample >= cutoff
            std::size_t lo = 0, hi = count_;
            while (lo < hi) {
                const std::size_t mid = lo + (hi - lo) / 2;
                const auto &pt = data_[(oldest + mid) % capacity_];
                if (pt.timestampSec < cutoff) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            startOffset = lo;
        }

        const std::size_t visibleCount = count_ - startOffset;
        if (visibleCount == 0) return {};

        if (maxPoints == 0 || visibleCount <= maxPoints) {
            std::vector<SamplePoint> out;
            out.reserve(visibleCount);
            for (std::size_t i = 0; i < visibleCount; ++i) {
                out.push_back(data_[(oldest + startOffset + i) % capacity_]);
            }
            return out;
        }

        // Min-max decimation: 2 output points per bucket (min & max in chronological order)
        const std::size_t buckets = std::max<std::size_t>(1, maxPoints / 2);
        std::vector<SamplePoint> out;
        out.reserve(buckets * 2);

        for (std::size_t b = 0; b < buckets; ++b) {
            const std::size_t bStart = (b * visibleCount) / buckets;
            const std::size_t bEnd = ((b + 1) * visibleCount) / buckets;
            if (bStart >= bEnd) continue;

            std::size_t minIdx = bStart;
            std::size_t maxIdx = bStart;
            double minV = data_[(oldest + startOffset + bStart) % capacity_].value;
            double maxV = minV;

            for (std::size_t i = bStart + 1; i < bEnd; ++i) {
                const double v = data_[(oldest + startOffset + i) % capacity_].value;
                if (v < minV) {
                    minV = v;
                    minIdx = i;
                }
                if (v > maxV) {
                    maxV = v;
                    maxIdx = i;
                }
            }

            const auto &pMin = data_[(oldest + startOffset + minIdx) % capacity_];
            const auto &pMax = data_[(oldest + startOffset + maxIdx) % capacity_];
            if (minIdx == maxIdx) {
                out.push_back(pMin);
            } else if (minIdx < maxIdx) {
                out.push_back(pMin);
                out.push_back(pMax);
            } else {
                out.push_back(pMax);
                out.push_back(pMin);
            }
        }
        return out;
    }

    ChannelStats stats() const {
        std::scoped_lock lock(mutex_);
        ChannelStats s;
        s.totalSamples = totalSamples_;
        s.bufferedSamples = count_;
        s.latestValue = latestValue_;
        s.latestTimestampSec = latestTimestamp_;
        s.minValue = (count_ > 0) ? minVal_ : 0.0;
        s.maxValue = (count_ > 0) ? maxVal_ : 0.0;
        s.sampleRateHz = estimatedRateHz_;
        return s;
    }

private:
    void pushUnlocked(double timestampSec, double value) {
        data_[writeIndex_] = SamplePoint{timestampSec, value};
        writeIndex_ = (writeIndex_ + 1) % capacity_;
        if (count_ < capacity_) {
            ++count_;
        }
        ++totalSamples_;
        latestValue_ = value;
        latestTimestamp_ = timestampSec;
        if (value < minVal_) minVal_ = value;
        if (value > maxVal_) maxVal_ = value;

        if (rateWindowSamples_ == 0) {
            rateWindowStartTs_ = timestampSec;
        }
        ++rateWindowSamples_;
        const double dt = timestampSec - rateWindowStartTs_;
        if (dt >= 0.5) {
            estimatedRateHz_ = static_cast<double>(rateWindowSamples_) / dt;
            rateWindowStartTs_ = timestampSec;
            rateWindowSamples_ = 0;
        }
    }

    mutable std::mutex mutex_;
    std::size_t capacity_;
    std::vector<SamplePoint> data_;
    std::size_t writeIndex_ = 0;
    std::size_t count_ = 0;
    std::uint64_t totalSamples_ = 0;
    double minVal_ = std::numeric_limits<double>::max();
    double maxVal_ = std::numeric_limits<double>::lowest();
    double latestValue_ = 0.0;
    double latestTimestamp_ = 0.0;
    double rateWindowStartTs_ = 0.0;
    std::uint64_t rateWindowSamples_ = 0;
    double estimatedRateHz_ = 0.0;
};

} // namespace emb
