#pragma once

#include <complex>
#include <cstddef>
#include <vector>

namespace emb::dsp {

enum class FftWindow {
    Rectangular,
    Hann,
    Hamming,
    BlackmanHarris,
    FlatTop
};

struct SpectrumResult {
    std::vector<double> freqHz;
    std::vector<double> magDb;
    double peakFreqHz = 0.0;
    double peakMagDb = -140.0;
    double rmsDb = -140.0;
    double snrDb = 0.0;
    double dcOffset = 0.0;
};

class FftEngine {
public:
    static std::size_t nextPowerOfTwo(std::size_t n);

    // In-place radix-2 Cooley-Tukey FFT (size must be power of two)
    static void fft(std::vector<std::complex<double>> &buf, bool inverse = false);

    static std::vector<double> makeWindow(std::size_t n, FftWindow type);

    static SpectrumResult computeSpectrum(const std::vector<double> &samples,
                                          double sampleRateHz,
                                          FftWindow window = FftWindow::Hann);
};

} // namespace emb::dsp
