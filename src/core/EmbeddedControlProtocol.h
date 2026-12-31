#pragma once

#include <QByteArray>
#include <QString>
#include <cstdint>
#include <vector>

namespace emb {

struct DfsdmHardwareConfig {
    int channel = 0;
    int sincOrder = 3;         // 0=FastSinc, 1..5=Sinc1..Sinc5
    int fosr = 64;             // Filter oversampling ratio
    int iosr = 1;              // Integrator oversampling ratio
    int rightBitShift = 4;     // Hardware right bit-shift (0..31)
    int offset = 0;            // Calibration offset
    int pdmClockKhz = 2048;    // CKOUT PDM clock in kHz
    double digitalGainDb = 0.0;
    bool hpfEnabled = true;
    bool channelEnabled = true;
    double beamSteerDeg = 0.0;
};

struct NoiseCancelConfig {
    bool runOnHardware = true;
    QString algorithm = QStringLiteral("nlms"); // bypass, nlms, spectral_sub, wiener, bandpass
    int taps = 32;
    double stepSizeMu = 0.05;
    double suppressionDb = 15.0;
    double gateThresholdDb = -50.0;
};

/**
 * Transport-agnostic Embedded Hardware Control Protocol (PC <-> STM32/ESP32).
 * Generates both JSON-RPC packets (ideal for MQTT/CLI) and compact CRC16-protected
 * Binary TLV frames (ideal for STM32 DMA UART / USB-CDC / UDP).
 */
class EmbeddedControlProtocol {
public:
    static constexpr std::uint8_t kMsgFilterCoeffs = 0x10;
    static constexpr std::uint8_t kMsgFilterBypass = 0x11;
    static constexpr std::uint8_t kMsgDfsdmConfig = 0x20;
    static constexpr std::uint8_t kMsgNoiseConfig = 0x21;
    static constexpr std::uint8_t kMsgPing = 0x05;

    static QByteArray makeFirFilterJson(int filterId, double sampleRateHz,
                                        const std::vector<double> &taps,
                                        const QString &format = QStringLiteral("f32"));
    static QByteArray makeIirSosJson(int filterId, double sampleRateHz,
                                     const std::vector<std::array<double, 6>> &sosStages,
                                     const QString &format = QStringLiteral("f32"));
    static QByteArray makeFilterBypassJson(int filterId, bool bypass);
    static QByteArray makeDfsdmConfigJson(const DfsdmHardwareConfig &cfg);
    static QByteArray makeNoiseCancelJson(const NoiseCancelConfig &cfg);

    static QByteArray makeFirFilterBinary(std::uint8_t seq, std::uint8_t filterId,
                                          const std::vector<float> &taps);
    static QByteArray makeDfsdmConfigBinary(std::uint8_t seq, const DfsdmHardwareConfig &cfg);
};

} // namespace emb
