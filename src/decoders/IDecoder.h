#pragma once

#include <QByteArray>
#include <QString>
#include <vector>

namespace emb {

struct DecodedSample {
    QString label;
    double value = 0.0;
    double timestampSec = 0.0;
};

enum class DecoderType {
    AsciiKvCsv,
    JsonLines,
    BinaryFrame
};

/**
 * Pluggable streaming protocol decoder.
 * Implementations buffer incomplete frames/lines internally across transport chunks.
 */
class IDecoder {
public:
    virtual ~IDecoder() = default;
    virtual QString name() const = 0;
    virtual std::vector<DecodedSample> feed(const QByteArray &chunk, double receiveTimeSec) = 0;
    virtual void reset() = 0;
};

} // namespace emb
