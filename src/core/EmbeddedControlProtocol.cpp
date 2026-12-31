#include "core/EmbeddedControlProtocol.h"

#include "decoders/BinaryFrameDecoder.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <array>
#include <cstring>

namespace emb {

QByteArray EmbeddedControlProtocol::makeFirFilterJson(int filterId,
                                                      double sampleRateHz,
                                                      const std::vector<double> &taps,
                                                      const QString &format) {
    QJsonObject obj;
    obj[QStringLiteral("cmd")] = QStringLiteral("filter.set");
    obj[QStringLiteral("id")] = filterId;
    obj[QStringLiteral("type")] = QStringLiteral("fir");
    obj[QStringLiteral("fs")] = sampleRateHz;
    obj[QStringLiteral("fmt")] = format;

    QJsonArray arr;
    for (double b : taps) arr.append(b);
    obj[QStringLiteral("b")] = arr;

    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray EmbeddedControlProtocol::makeIirSosJson(int filterId,
                                                   double sampleRateHz,
                                                   const std::vector<std::array<double, 6>> &sosStages,
                                                   const QString &format) {
    QJsonObject obj;
    obj[QStringLiteral("cmd")] = QStringLiteral("filter.set");
    obj[QStringLiteral("id")] = filterId;
    obj[QStringLiteral("type")] = QStringLiteral("iir_sos");
    obj[QStringLiteral("fs")] = sampleRateHz;
    obj[QStringLiteral("fmt")] = format;

    QJsonArray stagesArr;
    for (const auto &s : sosStages) {
        QJsonArray row;
        for (double c : s) row.append(c);
        stagesArr.append(row);
    }
    obj[QStringLiteral("stages")] = stagesArr;

    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray EmbeddedControlProtocol::makeFilterBypassJson(int filterId, bool bypass) {
    QJsonObject obj;
    obj[QStringLiteral("cmd")] = QStringLiteral("filter.bypass");
    obj[QStringLiteral("id")] = filterId;
    obj[QStringLiteral("bypass")] = bypass;
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray EmbeddedControlProtocol::makeDfsdmConfigJson(const DfsdmHardwareConfig &cfg) {
    QJsonObject obj;
    obj[QStringLiteral("cmd")] = QStringLiteral("dfsdm.cfg");
    obj[QStringLiteral("ch")] = cfg.channel;
    obj[QStringLiteral("sinc")] = cfg.sincOrder;
    obj[QStringLiteral("fosr")] = cfg.fosr;
    obj[QStringLiteral("iosr")] = cfg.iosr;
    obj[QStringLiteral("shift")] = cfg.rightBitShift;
    obj[QStringLiteral("offset")] = cfg.offset;
    obj[QStringLiteral("pdm_khz")] = cfg.pdmClockKhz;
    obj[QStringLiteral("gain_db")] = cfg.digitalGainDb;
    obj[QStringLiteral("hpf")] = cfg.hpfEnabled;
    obj[QStringLiteral("en")] = cfg.channelEnabled;
    obj[QStringLiteral("steer_deg")] = cfg.beamSteerDeg;
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray EmbeddedControlProtocol::makeNoiseCancelJson(const NoiseCancelConfig &cfg) {
    QJsonObject obj;
    obj[QStringLiteral("cmd")] = QStringLiteral("audio.nc");
    obj[QStringLiteral("hw")] = cfg.runOnHardware;
    obj[QStringLiteral("algo")] = cfg.algorithm;
    obj[QStringLiteral("taps")] = cfg.taps;
    obj[QStringLiteral("mu")] = cfg.stepSizeMu;
    obj[QStringLiteral("supp_db")] = cfg.suppressionDb;
    obj[QStringLiteral("gate_db")] = cfg.gateThresholdDb;
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

QByteArray EmbeddedControlProtocol::makeFirFilterBinary(std::uint8_t seq,
                                                        std::uint8_t filterId,
                                                        const std::vector<float> &taps) {
    QByteArray payload;
    const std::uint16_t count = static_cast<std::uint16_t>(taps.size());
    payload.reserve(4 + static_cast<int>(count * 4));
    payload.append(static_cast<char>(filterId));
    payload.append(static_cast<char>(0x01)); // 1 = FIR float32
    payload.append(static_cast<char>(count & 0xFF));
    payload.append(static_cast<char>((count >> 8) & 0xFF));
    for (float c : taps) {
        char raw[4];
        std::memcpy(raw, &c, 4);
        payload.append(raw, 4);
    }
    return BinaryFrameDecoder::buildFrame(kMsgFilterCoeffs, seq, payload);
}

QByteArray EmbeddedControlProtocol::makeDfsdmConfigBinary(std::uint8_t seq, const DfsdmHardwareConfig &cfg) {
    QByteArray payload;
    payload.reserve(16);
    payload.append(static_cast<char>(cfg.channel & 0xFF));
    payload.append(static_cast<char>(cfg.sincOrder & 0xFF));
    const std::uint16_t fosr = static_cast<std::uint16_t>(cfg.fosr);
    const std::uint16_t iosr = static_cast<std::uint16_t>(cfg.iosr);
    const std::uint16_t pdmKhz = static_cast<std::uint16_t>(cfg.pdmClockKhz);
    payload.append(static_cast<char>(fosr & 0xFF));
    payload.append(static_cast<char>((fosr >> 8) & 0xFF));
    payload.append(static_cast<char>(iosr & 0xFF));
    payload.append(static_cast<char>((iosr >> 8) & 0xFF));
    payload.append(static_cast<char>(cfg.rightBitShift & 0xFF));
    payload.append(static_cast<char>((cfg.hpfEnabled ? 1 : 0) | (cfg.channelEnabled ? 2 : 0)));
    payload.append(static_cast<char>(pdmKhz & 0xFF));
    payload.append(static_cast<char>((pdmKhz >> 8) & 0xFF));
    const float gainF = static_cast<float>(cfg.digitalGainDb);
    char gRaw[4];
    std::memcpy(gRaw, &gainF, 4);
    payload.append(gRaw, 4);
    return BinaryFrameDecoder::buildFrame(kMsgDfsdmConfig, seq, payload);
}

} // namespace emb
