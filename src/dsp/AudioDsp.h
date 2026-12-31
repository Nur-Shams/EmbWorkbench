#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace emb::dsp {

struct DfsdmAnalysis {
    double outputSampleRateHz = 0.0;
    double rawFilterBits = 0.0;
    double effectiveBitsAfterShift = 0.0;
    int recommendedBitShift = 0;
    bool overflowRisk = false;
    std::string summary;
};

class DfsdmCalculator {
public:
    static DfsdmAnalysis analyze(int pdmClockKhz, int sincOrder, int fosr, int iosr, int rightBitShift);
};

struct MicPosition {
    double xMm = 0.0;
    double yMm = 0.0;
};

enum class ArrayPreset {
    Linear2,
    Circular4,
    Circular6,
    Circular8,
    Square4
};

struct DoaResult {
    double estimatedAzimuthDeg = 0.0;
    double confidence = 0.0; // 0..1 peak-to-mean ratio normalized
    std::vector<double> anglesDeg;
    std::vector<double> spatialPower; // normalized 0..1 SRP-PHAT curve
};

/**
 * Multi-microphone Direction-of-Arrival (DoA) estimator using GCC-PHAT + SRP-PHAT.
 */
class DoaEstimator {
public:
    static std::vector<MicPosition> presetGeometry(ArrayPreset preset, double radiusOrSpacingMm = 45.0);

    static DoaResult estimateSrpPhat(const std::vector<std::vector<double>> &micChannels,
                                     const std::vector<MicPosition> &mics,
                                     double sampleRateHz,
                                     double speedOfSoundMps = 343.0);

    // Generates realistic multi-mic delayed broadband acoustic signal + noise for testing/simulation
    static std::vector<std::vector<double>> simulateMicArrayFrame(
        const std::vector<MicPosition> &mics,
        double sampleRateHz,
        std::size_t frameSamples,
        double sourceAzimuthDeg,
        double noiseStdDev,
        double phaseOffsetSec,
        double speedOfSoundMps = 343.0);
};

enum class NoiseAlgo {
    Bypass,
    NlmsAdaptive,
    RlsAdaptive,
    SpectralSubtraction,
    WienerFilter,
    VoiceBandpass
};

struct NoiseCancelResult {
    std::vector<double> cleaned;
    double snrImprovementDb = 0.0;
};

/**
 * Host-side real-time audio noise cancellation toolkit (mirrors MCU DSP modes).
 */
class NoiseCanceller {
public:
    static NoiseCancelResult process(const std::vector<double> &primary,
                                     const std::vector<double> &reference,
                                     double sampleRateHz,
                                     NoiseAlgo algo,
                                     int taps = 32,
                                     double mu = 0.08,
                                     double suppressionFactor = 1.8);
};

bool writeWav16(const std::string &filePath,
                const std::vector<std::vector<double>> &channels,
                int sampleRateHz);

} // namespace emb::dsp
