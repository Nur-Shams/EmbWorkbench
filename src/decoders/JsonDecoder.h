#pragma once

#include "decoders/IDecoder.h"

namespace emb {

/**
 * Newline-delimited JSON decoder (also supports standalone JSON payloads for MQTT/UDP).
 * Recursively flattens nested numeric fields into dot-separated channel labels:
 *   {"imu": {"roll": 1.2, "pitch": -3.4}, "temp": 25.1}
 *   -> imu.roll, imu.pitch, temp
 */
class JsonDecoder final : public IDecoder {
public:
    QString name() const override { return QStringLiteral("JSON Telemetry"); }
    std::vector<DecodedSample> feed(const QByteArray &chunk, double receiveTimeSec) override;
    void reset() override;

private:
    void parseJsonDocument(const QByteArray &docBytes, double receiveTimeSec, std::vector<DecodedSample> &out);
    QByteArray buffer_;
};

} // namespace emb
