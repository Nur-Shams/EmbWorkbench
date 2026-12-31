#pragma once

#include "decoders/IDecoder.h"

#include <cstdint>

namespace emb {

/**
 * Compact Binary TLV Frame Decoder for high-speed MCU telemetry & DFSDM audio streams.
 *
 * Wire format (Little-Endian):
 *   [0xAA][0x55][MsgType:u8][Seq:u8][PayloadLen:u16][Payload...][CRC16-CCITT:u16]
 *
 * Supported MsgTypes:
 *   0x01 = Float32 channel array (N * 4 bytes -> ch0..chN-1)
 *   0x02 = Int16 channel array   (N * 2 bytes -> ch0..chN-1)
 *   0x03 = Int32 channel array   (N * 4 bytes -> ch0..chN-1)
 */
class BinaryFrameDecoder final : public IDecoder {
public:
    static constexpr std::uint8_t kSync0 = 0xAA;
    static constexpr std::uint8_t kSync1 = 0x55;
    static constexpr std::uint8_t kMsgFloat32 = 0x01;
    static constexpr std::uint8_t kMsgInt16 = 0x02;
    static constexpr std::uint8_t kMsgInt32 = 0x03;

    QString name() const override { return QStringLiteral("Binary Framed (CRC16)"); }
    std::vector<DecodedSample> feed(const QByteArray &chunk, double receiveTimeSec) override;
    void reset() override;

    std::uint64_t validFrames() const { return validFrames_; }
    std::uint64_t crcErrors() const { return crcErrors_; }
    std::uint64_t droppedSeqCount() const { return droppedSeqCount_; }

    static std::uint16_t crc16Ccitt(const std::uint8_t *data, std::size_t len);
    static QByteArray buildFrame(std::uint8_t msgType, std::uint8_t seq, const QByteArray &payload);

private:
    QByteArray rxBuffer_;
    bool hasLastSeq_ = false;
    std::uint8_t lastSeq_ = 0;
    std::uint64_t validFrames_ = 0;
    std::uint64_t crcErrors_ = 0;
    std::uint64_t droppedSeqCount_ = 0;
};

} // namespace emb
