#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

namespace emb::dsp {

enum class FilterClass { FIR, IIR };

enum class FilterBandType {
    Lowpass,
    Highpass,
    Bandpass,
    Bandstop,
    Notch,
    PeakingEQ
};

enum class FirWindowType {
    Rectangular,
    Hann,
    Hamming,
    Blackman,
    Kaiser
};

enum class IirPrototype {
    Butterworth,
    Chebyshev1,
    BiquadRBJ
};

enum class QuantFormat {
    Double,
    Float32,
    Q15,
    Q31
};

struct FilterSpec {
    FilterClass filterClass = FilterClass::FIR;
    FilterBandType bandType = FilterBandType::Lowpass;
    FirWindowType firWindow = FirWindowType::Hamming;
    IirPrototype iirProto = IirPrototype::Butterworth;
    QuantFormat quantFormat = QuantFormat::Float32;

    double sampleRateHz = 1000.0;
    double cutoffLowHz = 100.0;
    double cutoffHighHz = 250.0; // used for BP / BS
    int order = 31;              // FIR taps (forced odd for HP/BS) or IIR order (1..12)
    double passbandRippleDb = 1.0;
    double kaiserBeta = 5.65;
    double qFactor = 5.0;        // used for Notch / PeakingEQ
    double gainDb = 6.0;         // used for PeakingEQ
};

// Second-Order Section: H(z) = (b0 + b1*z^-1 + b2*z^-2) / (1 + a1*z^-1 + a2*z^-2)
// Stored as [b0, b1, b2, a0(=1), a1, a2]
using SosStage = std::array<double, 6>;

struct FilterDesignResult {
    FilterSpec spec;
    std::vector<double> firTaps;    // populated for FIR
    std::vector<SosStage> sos;      // populated for IIR
    int qPostShift = 0;             // power-of-2 shift for Q15/Q31 CMSIS-DSP

    std::vector<std::complex<double>> poles;
    std::vector<std::complex<double>> zeros;
    bool isStable = true;
    double maxPoleRadius = 0.0;
};

struct FrequencyResponse {
    std::vector<double> freqHz;
    std::vector<double> magDb;
    std::vector<double> phaseDeg;
    std::vector<double> groupDelaySamples;
};

class FilterDesigner {
public:
    static FilterDesignResult design(const FilterSpec &spec);
    static FilterDesignResult quantize(const FilterDesignResult &ideal, QuantFormat fmt);

    static std::complex<double> evaluateAt(const FilterDesignResult &filter, double normFreqRad);
    static FrequencyResponse computeFrequencyResponse(const FilterDesignResult &filter, int numPoints = 512);
    static std::vector<double> computeImpulseResponse(const FilterDesignResult &filter, int length = 128);
    static std::vector<double> computeStepResponse(const FilterDesignResult &filter, int length = 128);

    static std::vector<double> applyFilter(const FilterDesignResult &filter, const std::vector<double> &input);
    static std::string generateCmsisCode(const FilterDesignResult &filter, const std::string &symbolPrefix = "emb_filter");
};

} // namespace emb::dsp
