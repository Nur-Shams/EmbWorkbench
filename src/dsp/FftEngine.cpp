#include "dsp/FftEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace emb::dsp {

namespace {
constexpr double kPi = std::numbers::pi;
}

std::size_t FftEngine::nextPowerOfTwo(std::size_t n) {
    std::size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

void FftEngine::fft(std::vector<std::complex<double>> &a, bool inverse) {
    const std::size_t n = a.size();
    if (n <= 1) return;

    // Bit-reversal permutation
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }

    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = 2.0 * kPi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        const std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            const std::size_t half = len >> 1;
            for (std::size_t j = 0; j < half; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + half] * w;
                a[i + j] = u + v;
                a[i + j + half] = u - v;
                w *= wlen;
            }
        }
    }

    if (inverse) {
        const double invN = 1.0 / static_cast<double>(n);
        for (auto &x : a) x *= invN;
    }
}

std::vector<double> FftEngine::makeWindow(std::size_t n, FftWindow type) {
    std::vector<double> w(n, 1.0);
    if (n <= 1) return w;
    const double denom = static_cast<double>(n - 1);
    for (std::size_t i = 0; i < n; ++i) {
        const double x = static_cast<double>(i) / denom;
        switch (type) {
        case FftWindow::Rectangular:
            w[i] = 1.0;
            break;
        case FftWindow::Hann:
            w[i] = 0.5 * (1.0 - std::cos(2.0 * kPi * x));
            break;
        case FftWindow::Hamming:
            w[i] = 0.54 - 0.46 * std::cos(2.0 * kPi * x);
            break;
        case FftWindow::BlackmanHarris:
            w[i] = 0.35875 - 0.48829 * std::cos(2.0 * kPi * x)
                   + 0.14128 * std::cos(4.0 * kPi * x)
                   - 0.01168 * std::cos(6.0 * kPi * x);
            break;
        case FftWindow::FlatTop:
            w[i] = 0.21557895 - 0.41663158 * std::cos(2.0 * kPi * x)
                   + 0.277263158 * std::cos(4.0 * kPi * x)
                   - 0.083578947 * std::cos(6.0 * kPi * x)
                   + 0.006947368 * std::cos(8.0 * kPi * x);
            break;
        }
    }
    return w;
}

SpectrumResult FftEngine::computeSpectrum(const std::vector<double> &samples,
                                          double sampleRateHz,
                                          FftWindow window) {
    SpectrumResult res;
    if (samples.empty() || sampleRateHz <= 0.0) return res;

    const std::size_t nIn = samples.size();
    const std::size_t nFft = nextPowerOfTwo(nIn);

    double mean = 0.0;
    double sqSum = 0.0;
    for (double s : samples) {
        mean += s;
        sqSum += s * s;
    }
    mean /= static_cast<double>(nIn);
    res.dcOffset = mean;
    res.rmsDb = 20.0 * std::log10(std::max(1e-7, std::sqrt(sqSum / static_cast<double>(nIn))));

    const auto win = makeWindow(nIn, window);
    double winSum = 0.0;
    for (double v : win) winSum += v;
    if (winSum < 1e-9) winSum = 1.0;

    std::vector<std::complex<double>> buf(nFft, {0.0, 0.0});
    for (std::size_t i = 0; i < nIn; ++i) {
        buf[i] = {(samples[i] - mean) * win[i], 0.0};
    }
    fft(buf, false);

    const std::size_t bins = nFft / 2 + 1;
    res.freqHz.resize(bins);
    res.magDb.resize(bins);

    double peakMag = -1e9;
    std::size_t peakBin = 0;
    double totalPower = 0.0;
    double peakPower = 0.0;

    for (std::size_t k = 0; k < bins; ++k) {
        res.freqHz[k] = static_cast<double>(k) * sampleRateHz / static_cast<double>(nFft);
        const double scale = (k == 0 || k == bins - 1) ? (1.0 / winSum) : (2.0 / winSum);
        const double mag = std::abs(buf[k]) * scale;
        const double db = 20.0 * std::log10(std::max(1e-7, mag));
        res.magDb[k] = db;

        if (k > 0) {
            const double p = mag * mag;
            totalPower += p;
            if (db > peakMag) {
                peakMag = db;
                peakBin = k;
            }
        }
    }

    res.peakFreqHz = res.freqHz[peakBin];
    res.peakMagDb = peakMag;

    // Estimate SNR using peak +/- 2 bins vs remaining bins
    for (std::size_t k = (peakBin > 2 ? peakBin - 2 : 1); k <= std::min(bins - 1, peakBin + 2); ++k) {
        const double mag = std::pow(10.0, res.magDb[k] / 20.0);
        peakPower += mag * mag;
    }
    const double noisePower = std::max(1e-14, totalPower - peakPower);
    res.snrDb = 10.0 * std::log10(std::max(1e-14, peakPower) / noisePower);
    return res;
}

} // namespace emb::dsp
