#include "decoders/BinaryFrameDecoder.h"

#include <cstring>

namespace emb {

std::uint16_t BinaryFrameDecoder::crc16Ccitt(const std::uint8_t *data, std::size_t len) {
    std::uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<std::uint16_t>(data[i]) << 8;
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x8000) {
                crc = static_cast<std::uint16_t>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

QByteArray BinaryFrameDecoder::buildFrame(std::uint8_t msgType, std::uint8_t seq, const QByteArray &payload) {
    QByteArray frame;
    frame.reserve(6 + payload.size() + 2);
    frame.append(static_cast<char>(kSync0));
    frame.append(static_cast<char>(kSync1));
    frame.append(static_cast<char>(msgType));
    frame.append(static_cast<char>(seq));
    const std::uint16_t len = static_cast<std::uint16_t>(payload.size());
    frame.append(static_cast<char>(len & 0xFF));
    frame.append(static_cast<char>((len >> 8) & 0xFF));
    frame.append(payload);

    const std::uint16_t crc = crc16Ccitt(
        reinterpret_cast<const std::uint8_t *>(frame.constData() + 2),
        static_cast<std::size_t>(4 + payload.size()));
    frame.append(static_cast<char>(crc & 0xFF));
    frame.append(static_cast<char>((crc >> 8) & 0xFF));
    return frame;
}

std::vector<DecodedSample> BinaryFrameDecoder::feed(const QByteArray &chunk, double receiveTimeSec) {
    std::vector<DecodedSample> out;
    if (chunk.isEmpty()) return out;

    rxBuffer_.append(chunk);
    if (rxBuffer_.size() > 262144) {
        rxBuffer_.remove(0, rxBuffer_.size() - 16384);
    }

    int offset = 0;
    const int size = rxBuffer_.size();

    while (size - offset >= 8) {
        const auto *bytes = reinterpret_cast<const std::uint8_t *>(rxBuffer_.constData() + offset);
        if (bytes[0] != kSync0 || bytes[1] != kSync1) {
            ++offset;
            continue;
        }

        const std::uint8_t msgType = bytes[2];
        const std::uint8_t seq = bytes[3];
        const std::uint16_t payloadLen = static_cast<std::uint16_t>(bytes[4] | (static_cast<std::uint16_t>(bytes[5]) << 8));
        if (payloadLen > 4096) {
            // Invalid length -> advance past sync byte to resync
            ++offset;
            continue;
        }

        const int frameLen = 6 + static_cast<int>(payloadLen) + 2;
        if (size - offset < frameLen) {
            break; // wait for more bytes
        }

        const std::uint16_t expectedCrc = crc16Ccitt(bytes + 2, 4 + payloadLen);
        const std::uint16_t actualCrc = static_cast<std::uint16_t>(
            bytes[6 + payloadLen] | (static_cast<std::uint16_t>(bytes[7 + payloadLen]) << 8));

        if (expectedCrc != actualCrc) {
            ++crcErrors_;
            ++offset;
            continue;
        }

        ++validFrames_;
        if (hasLastSeq_) {
            const std::uint8_t expectedSeq = static_cast<std::uint8_t>(lastSeq_ + 1);
            if (seq != expectedSeq) {
                droppedSeqCount_ += static_cast<std::uint8_t>(seq - expectedSeq);
            }
        }
        hasLastSeq_ = true;
        lastSeq_ = seq;

        const std::uint8_t *payload = bytes + 6;
        if (msgType == kMsgFloat32 && (payloadLen % 4) == 0) {
            const int count = payloadLen / 4;
            for (int i = 0; i < count; ++i) {
                float v = 0.0f;
                std::memcpy(&v, payload + i * 4, sizeof(float));
                out.push_back(DecodedSample{QStringLiteral("ch%1").arg(i), static_cast<double>(v), receiveTimeSec});
            }
        } else if (msgType == kMsgInt16 && (payloadLen % 2) == 0) {
            const int count = payloadLen / 2;
            for (int i = 0; i < count; ++i) {
                std::int16_t v = 0;
                std::memcpy(&v, payload + i * 2, sizeof(std::int16_t));
                out.push_back(DecodedSample{QStringLiteral("ch%1").arg(i), static_cast<double>(v), receiveTimeSec});
            }
        } else if (msgType == kMsgInt32 && (payloadLen % 4) == 0) {
            const int count = payloadLen / 4;
            for (int i = 0; i < count; ++i) {
                std::int32_t v = 0;
                std::memcpy(&v, payload + i * 4, sizeof(std::int32_t));
                out.push_back(DecodedSample{QStringLiteral("ch%1").arg(i), static_cast<double>(v), receiveTimeSec});
            }
        }

        offset += frameLen;
    }

    if (offset > 0) {
        rxBuffer_.remove(0, offset);
    }
    return out;
}

void BinaryFrameDecoder::reset() {
    rxBuffer_.clear();
    hasLastSeq_ = false;
    lastSeq_ = 0;
    validFrames_ = 0;
    crcErrors_ = 0;
    droppedSeqCount_ = 0;
}

} // namespace emb
