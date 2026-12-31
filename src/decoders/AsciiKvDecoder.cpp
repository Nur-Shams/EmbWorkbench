#include "decoders/AsciiKvDecoder.h"

#include <QRegularExpression>
#include <QStringList>

namespace emb {

namespace {
bool isNumberToken(const QString &token, double &outValue) {
    bool ok = false;
    const double v = token.toDouble(&ok);
    if (ok) {
        outValue = v;
    }
    return ok;
}
} // namespace

std::vector<DecodedSample> AsciiKvDecoder::feed(const QByteArray &chunk, double receiveTimeSec) {
    std::vector<DecodedSample> out;
    if (chunk.isEmpty()) return out;

    lineBuffer_.append(chunk);
    // Cap buffer to avoid runaway memory on non-terminated binary garbage
    if (lineBuffer_.size() > 65536) {
        lineBuffer_.remove(0, lineBuffer_.size() - 4096);
    }

    int start = 0;
    for (int i = 0; i < lineBuffer_.size(); ++i) {
        const char c = lineBuffer_.at(i);
        if (c == '\n' || c == '\r') {
            if (i > start) {
                const QString line = QString::fromUtf8(lineBuffer_.constData() + start, i - start);
                parseLine(line, receiveTimeSec, out);
            }
            start = i + 1;
        }
    }

    if (start > 0) {
        lineBuffer_.remove(0, start);
    }
    return out;
}

void AsciiKvDecoder::parseLine(const QString &line, double receiveTimeSec, std::vector<DecodedSample> &out) {
    static const QRegularExpression sepRe(QStringLiteral("[=,;:]"));
    static const QRegularExpression wsRe(QStringLiteral("\\s+"));

    QString normalized = line;
    normalized.replace(sepRe, QStringLiteral(" "));
    const QStringList tokens = normalized.simplified().split(wsRe, Qt::SkipEmptyParts);
    if (tokens.isEmpty()) return;

    int unnamedIndex = 0;
    for (int i = 0; i < tokens.size(); ++i) {
        double val = 0.0;
        if (!isNumberToken(tokens[i], val)) {
            continue;
        }

        double prevVal = 0.0;
        if (i > 0 && !isNumberToken(tokens[i - 1], prevVal)) {
            out.push_back(DecodedSample{tokens[i - 1], val, receiveTimeSec});
        } else {
            out.push_back(DecodedSample{QStringLiteral("Ch%1").arg(unnamedIndex++), val, receiveTimeSec});
        }
    }
}

void AsciiKvDecoder::reset() {
    lineBuffer_.clear();
}

} // namespace emb
