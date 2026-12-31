#pragma once

#include "decoders/IDecoder.h"

namespace emb {

/**
 * Backward-compatible ASCII key-value and CSV telemetry decoder.
 * Supports original QtSerialMonitor formats:
 *   - "Roll = 1.23 Pitch = 45.6"
 *   - "Voltage: 3.31\tCurrent: 0.42"
 *   - "1.23, 4.56, 7.89"  -> Graph 0, Graph 1, Graph 2
 */
class AsciiKvDecoder final : public IDecoder {
public:
    QString name() const override { return QStringLiteral("ASCII Key-Value / CSV"); }
    std::vector<DecodedSample> feed(const QByteArray &chunk, double receiveTimeSec) override;
    void reset() override;

private:
    void parseLine(const QString &line, double receiveTimeSec, std::vector<DecodedSample> &out);
    QByteArray lineBuffer_;
};

} // namespace emb
