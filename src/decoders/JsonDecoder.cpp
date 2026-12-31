#include "decoders/JsonDecoder.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

namespace emb {

namespace {
void flattenJsonValue(const QString &prefix,
                      const QJsonValue &val,
                      double ts,
                      std::vector<DecodedSample> &out) {
    if (val.isDouble()) {
        out.push_back(DecodedSample{prefix, val.toDouble(), ts});
    } else if (val.isBool()) {
        out.push_back(DecodedSample{prefix, val.toBool() ? 1.0 : 0.0, ts});
    } else if (val.isObject()) {
        const QJsonObject obj = val.toObject();
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            const QString key = prefix.isEmpty() ? it.key() : (prefix + QLatin1Char('.') + it.key());
            flattenJsonValue(key, it.value(), ts, out);
        }
    } else if (val.isArray()) {
        const QJsonArray arr = val.toArray();
        for (qsizetype i = 0; i < arr.size(); ++i) {
            const QString key = QStringLiteral("%1[%2]").arg(prefix).arg(i);
            flattenJsonValue(key, arr.at(i), ts, out);
        }
    }
}
} // namespace

std::vector<DecodedSample> JsonDecoder::feed(const QByteArray &chunk, double receiveTimeSec) {
    std::vector<DecodedSample> out;
    if (chunk.isEmpty()) return out;

    // Fast path for complete standalone JSON datagrams (e.g., UDP/MQTT without trailing newline)
    if (buffer_.isEmpty()) {
        const QByteArray trimmed = chunk.trimmed();
        if (trimmed.startsWith('{') && trimmed.endsWith('}')) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                flattenJsonValue(QString(), doc.object(), receiveTimeSec, out);
                return out;
            }
        }
    }

    buffer_.append(chunk);
    if (buffer_.size() > 131072) {
        buffer_.remove(0, buffer_.size() - 8192);
    }

    int start = 0;
    for (int i = 0; i < buffer_.size(); ++i) {
        if (buffer_.at(i) == '\n') {
            const QByteArray line = buffer_.mid(start, i - start).trimmed();
            if (!line.isEmpty()) {
                parseJsonDocument(line, receiveTimeSec, out);
            }
            start = i + 1;
        }
    }

    if (start > 0) {
        buffer_.remove(0, start);
    }
    return out;
}

void JsonDecoder::parseJsonDocument(const QByteArray &docBytes, double receiveTimeSec, std::vector<DecodedSample> &out) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(docBytes, &err);
    if (err.error == QJsonParseError::NoError && doc.isObject()) {
        flattenJsonValue(QString(), doc.object(), receiveTimeSec, out);
    }
}

void JsonDecoder::reset() {
    buffer_.clear();
}

} // namespace emb
