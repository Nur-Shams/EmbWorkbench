#include "dsp/AudioDsp.h"

#include "dsp/FftEngine.h"
#include "dsp/FilterDesign.h"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <numbers>
#include <random>
#include <sstream>

namespace emb::dsp {

namespace {
constexpr double kPi = std::numbers::pi;
}

DfsdmAnalysis DfsdmCalculator::analyze(int pdmClockKhz, int sincOrder, int fosr, int iosr, int rightBitShift) {
    DfsdmAnalysis res;
    const int safeFosr = std::max(1, fosr);
    const int safeIosr = std::max(1, iosr);
    const int orderPow = (sincOrder == 0) ? 2 : std::clamp(sincOrder, 1, 5); // FastSinc behaves as order 2 gain-wise

    res.outputSampleRateHz = (static_cast<double>(pdmClockKhz) * 1000.0) /
                             (static_cast<double>(safeFosr) * static_cast<double>(safeIosr));

    // STM32 DFSDM max magnitude: (FOSR^order) * IOSR (plus 1 sign bit -> 24-bit signed DATAR holds 23 mag bits)
    res.rawFilterBits = static_cast<double>(orderPow) * std::log2(static_cast<double>(safeFosr))
                        + std::log2(static_cast<double>(safeIosr)) + 1.0;
    res.recommendedBitShift = std::max(0, static_cast<int>(std::ceil(res.rawFilterBits - 24.0)));
    res.effectiveBitsAfterShift = res.rawFilterBits - static_cast<double>(rightBitShift);
    res.overflowRisk = (res.effectiveBitsAfterShift > 24.0);

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << "Fs = " << res.outputSampleRateHz << " Hz | Raw = " << res.rawFilterBits
        << " bits | After >>" << rightBitShift << " = " << res.effectiveBitsAfterShift << " bits";
    if (res.overflowRisk) {
        oss << "  [OVERFLOW RISK! Set RightShift >= " << res.recommendedBitShift << "]";
    } else {
        oss << "  [OK within 24-bit DATAR]";
    }
    res.summary = oss.str();
    return res;
}

std::vector<MicPosition> DoaEstimator::presetGeometry(ArrayPreset preset, double radiusOrSpacingMm) {
    std::vector<MicPosition> mics;
    const double r = std::max(5.0, radiusOrSpacingMm);
    switch (preset) {
    case ArrayPreset::Linear2:
        mics = {{-0.5 * r, 0.0}, {0.5 * r, 0.0}};
        break;
    case ArrayPreset::Square4:
        mics = {{-0.5 * r, -0.5 * r}, {0.5 * r, -0.5 * r}, {0.5 * r, 0.5 * r}, {-0.5 * r, 0.5 * r}};
        break;
    case ArrayPreset::Circular4:
    case ArrayPreset::Circular6:
    case ArrayPreset::Circular8: {
        const int count = (preset == ArrayPreset::Circular4) ? 4 : (preset == ArrayPreset::Circular6 ? 6 : 8);
        for (int i = 0; i < count; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(count);
            mics.push_back({r * std::cos(ang), r * std::sin(ang)});
        }
        break;
    }
    }
    return mics;
}

DoaResult DoaEstimator::estimateSrpPhat(const std::vector<std::vector<double>> &micChannels,
                                        const std::vector<MicPosition> &mics,
                                        double sampleRateHz,
                                        double speedOfSoundMps) {
    DoaResult out;
    const std::size_t M = std::min(micChannels.size(), mics.size());
    if (M < 2 || micChannels[0].size() < 32 || sampleRateHz <= 0.0) return out;

    const std::size_t frameLen = micChannels[0].size();
    const std::size_t nFft = FftEngine::nextPowerOfTwo(frameLen * 2);
    const auto win = FftEngine::makeWindow(frameLen, FftWindow::Hann);

    // Precompute FFT of each microphone channel
    std::vector<std::vector<std::complex<double>>> specs(M, std::vector<std::complex<double>>(nFft, {0.0, 0.0}));
    for (std::size_t m = 0; m < M; ++m) {
        const std::size_t len = std::min(frameLen, micChannels[m].size());
        double mean = 0.0;
        for (std::size_t n = 0; n < len; ++n) mean += micChannels[m][n];
        mean /= static_cast<double>(len);
        for (std::size_t n = 0; n < len; ++n) {
            specs[m][n] = {(micChannels[m][n] - mean) * win[n], 0.0};
        }
        FftEngine::fft(specs[m], false);
    }

    // Compute GCC-PHAT for every unique microphone pair (i, j)
    struct PairGcc {
        std::size_t i;
        std::size_t j;
        std::vector<double> r; // circular lag buffer (length nFft)
    };
    std::vector<PairGcc> pairs;
    pairs.reserve((M * (M - 1)) / 2);

    std::vector<std::complex<double>> cross(nFft);
    for (std::size_t i = 0; i < M; ++i) {
        for (std::size_t j = i + 1; j < M; ++j) {
            for (std::size_t k = 0; k < nFft; ++k) {
                const auto g = specs[i][k] * std::conj(specs[j][k]);
                const double mag = std::abs(g);
                cross[k] = (mag > 1e-10) ? (g / mag) : std::complex<double>(0.0, 0.0);
            }
            FftEngine::fft(cross, true);
            PairGcc pg{i, j, std::vector<double>(nFft)};
            for (std::size_t k = 0; k < nFft; ++k) pg.r[k] = cross[k].real();
            pairs.push_back(std::move(pg));
        }
    }

    // Scan azimuth 0..358 deg in 2-deg steps via SRP-PHAT
    const int numAngles = 180;
    out.anglesDeg.resize(numAngles);
    out.spatialPower.resize(numAngles, 0.0);

    double maxPow = -1e18;
    double minPow = 1e18;
    double sumPow = 0.0;
    int bestIdx = 0;

    for (int a = 0; a < numAngles; ++a) {
        const double deg = static_cast<double>(a) * 2.0;
        const double rad = deg * kPi / 180.0;
        const double ux = std::cos(rad);
        const double uy = std::sin(rad);
        out.anglesDeg[static_cast<std::size_t>(a)] = deg;

        double acc = 0.0;
        for (const auto &pg : pairs) {
            // Delay of mic i relative to mic j for plane wave arriving FROM azimuth (ux, uy):
            // Wave hits mic closer to source first -> tau_i - tau_j = -((p_i - p_j) . u) / c
            const double dxM = (mics[pg.i].xMm - mics[pg.j].xMm) * 1e-3;
            const double dyM = (mics[pg.i].yMm - mics[pg.j].yMm) * 1e-3;
            const double lagSamples = -((dxM * ux + dyM * uy) / speedOfSoundMps) * sampleRateHz;

            // Linearly interpolate circular GCC-PHAT at fractional lag
            double wrapped = std::fmod(lagSamples, static_cast<double>(nFft));
            if (wrapped < 0.0) wrapped += static_cast<double>(nFft);
            const std::size_t idx0 = static_cast<std::size_t>(std::floor(wrapped)) % nFft;
            const std::size_t idx1 = (idx0 + 1) % nFft;
            const double frac = wrapped - std::floor(wrapped);
            acc += (1.0 - frac) * pg.r[idx0] + frac * pg.r[idx1];
        }

        out.spatialPower[static_cast<std::size_t>(a)] = acc;
        sumPow += acc;
        if (acc > maxPow) {
            maxPow = acc;
            bestIdx = a;
        }
        if (acc < minPow) minPow = acc;
    }

    out.estimatedAzimuthDeg = out.anglesDeg[static_cast<std::size_t>(bestIdx)];
    const double span = std::max(1e-12, maxPow - minPow);
    const double meanPow = sumPow / static_cast<double>(numAngles);
    out.confidence = std::clamp((maxPow - meanPow) / span, 0.0, 1.0);

    for (double &p : out.spatialPower) {
        p = (p - minPow) / span;
    }
    return out;
}

std::vector<std::vector<double>> DoaEstimator::simulateMicArrayFrame(
    const std::vector<MicPosition> &mics,
    double sampleRateHz,
    std::size_t frameSamples,
    double sourceAzimuthDeg,
    double noiseStdDev,
    double phaseOffsetSec,
    double speedOfSoundMps) {
    const std::size_t M = mics.size();
    std::vector<std::vector<double>> out(M, std::vector<double>(frameSamples, 0.0));

    const double rad = sourceAzimuthDeg * kPi / 180.0;
    const double ux = std::cos(rad);
    const double uy = std::sin(rad);

    // Deterministic seeded noise per phaseOffset so tests are reproducible yet vary over time
    std::mt19937 rng(static_cast<std::uint32_t>(phaseOffsetSec * 10000.0) + 1337u);
    std::normal_distribution<double> gauss(0.0, std::max(0.0, noiseStdDev));

    // Broadband speech-like multi-harmonic source (rich spectrum for sharp GCC-PHAT correlation)
    constexpr double freqs[] = {310.0, 640.0, 1120.0, 1850.0, 2740.0, 3920.0, 5180.0};
    constexpr double amps[]  = {0.26,  0.22,  0.20,   0.16,   0.13,   0.10,   0.08};

    for (std::size_t m = 0; m < M; ++m) {
        const double xM = mics[m].xMm * 1e-3;
        const double yM = mics[m].yMm * 1e-3;
        // Arrival delay tau_m = -(p_m . u) / c
        const double tau = -(xM * ux + yM * uy) / speedOfSoundMps;

        for (std::size_t n = 0; n < frameSamples; ++n) {
            const double t = phaseOffsetSec + static_cast<double>(n) / sampleRateHz - tau;
            double s = 0.0;
            for (int f = 0; f < 7; ++f) {
                s += amps[f] * std::sin(2.0 * kPi * freqs[f] * t + 0.37 * f);
            }
            // Add slight FM modulation so broadband cross-correlation has zero periodic ambiguity
            s += 0.14 * std::sin(2.0 * kPi * (900.0 * t + 12.0 * std::sin(2.0 * kPi * 7.0 * t)));
            out[m][n] = s + (noiseStdDev > 0.0 ? gauss(rng) : 0.0);
        }
    }
    return out;
}

NoiseCancelResult NoiseCanceller::process(const std::vector<double> &primary,
                                          const std::vector<double> &reference,
                                          double sampleRateHz,
                                          NoiseAlgo algo,
                                          int taps,
                                          double mu,
                                          double suppressionFactor) {
    NoiseCancelResult res;
    res.cleaned = primary;
    if (primary.empty() || algo == NoiseAlgo::Bypass) return res;

    const std::size_t N = primary.size();

    if (algo == NoiseAlgo::NlmsAdaptive && reference.size() == N) {
        const int L = std::clamp(taps, 4, 128);
        std::vector<double> w(static_cast<std::size_t>(L), 0.0);
        res.cleaned.resize(N);

        for (std::size_t n = 0; n < N; ++n) {
            double yHat = 0.0;
            double norm = 1e-6;
            for (int k = 0; k < L; ++k) {
                if (n >= static_cast<std::size_t>(k)) {
                    const double xk = reference[n - static_cast<std::size_t>(k)];
                    yHat += w[static_cast<std::size_t>(k)] * xk;
                    norm += xk * xk;
                }
            }
            const double err = primary[n] - yHat;
            res.cleaned[n] = err;
            const double step = mu / norm;
            for (int k = 0; k < L; ++k) {
                if (n >= static_cast<std::size_t>(k)) {
                    w[static_cast<std::size_t>(k)] += step * err * reference[n - static_cast<std::size_t>(k)];
                }
            }
        }
    } else if (algo == NoiseAlgo::RlsAdaptive && reference.size() == N) {
        // Eigen-accelerated Recursive Least Squares (RLS) adaptive noise canceller
        const int L = std::clamp(taps, 4, 64);
        const double lambda = 0.992;
        const double invLambda = 1.0 / lambda;
        Eigen::VectorXd w = Eigen::VectorXd::Zero(L);
        Eigen::MatrixXd P = Eigen::MatrixXd::Identity(L, L) * 100.0;
        Eigen::VectorXd x(L);
        res.cleaned.resize(N);

        for (std::size_t n = 0; n < N; ++n) {
            for (int k = 0; k < L; ++k) {
                x[k] = (n >= static_cast<std::size_t>(k)) ? reference[n - static_cast<std::size_t>(k)] : 0.0;
            }
            const Eigen::VectorXd Px = P * x;
            const double denom = lambda + x.dot(Px);
            const Eigen::VectorXd kGain = Px / std::max(1e-12, denom);
            const double err = primary[n] - w.dot(x);
            res.cleaned[n] = err;
            w.noalias() += kGain * err;
            P.noalias() = (P - kGain * Px.transpose()) * invLambda;
        }
    } else if (algo == NoiseAlgo::SpectralSubtraction || algo == NoiseAlgo::WienerFilter) {
        const std::size_t nFft = FftEngine::nextPowerOfTwo(N);
        std::vector<std::complex<double>> X(nFft, {0.0, 0.0});
        for (std::size_t i = 0; i < N; ++i) X[i] = {primary[i], 0.0};
        FftEngine::fft(X, false);

        // Estimate noise floor from median magnitude bin
        std::vector<double> mags(nFft / 2 + 1);
        for (std::size_t k = 0; k <= nFft / 2; ++k) mags[k] = std::abs(X[k]);
        std::vector<double> sortedMags = mags;
        std::nth_element(sortedMags.begin(), sortedMags.begin() + sortedMags.size() / 2, sortedMags.end());
        const double noiseEst = sortedMags[sortedMags.size() / 2] * std::max(0.5, suppressionFactor);
        const double noisePow = noiseEst * noiseEst;

        for (std::size_t k = 0; k < nFft; ++k) {
            const double m = std::abs(X[k]);
            const double p = m * m;
            double gain = 1.0;
            if (algo == NoiseAlgo::SpectralSubtraction) {
                const double cleanMag = std::max(0.08 * m, m - noiseEst);
                gain = (m > 1e-12) ? (cleanMag / m) : 0.0;
            } else {
                // Wiener gain: max(0.05, (P - N) / P)
                gain = (p > 1e-12) ? std::max(0.05, (p - noisePow) / p) : 0.05;
            }
            X[k] *= gain;
        }
        FftEngine::fft(X, true);
        res.cleaned.resize(N);
        for (std::size_t i = 0; i < N; ++i) res.cleaned[i] = X[i].real();
    } else if (algo == NoiseAlgo::VoiceBandpass) {
        FilterSpec sp;
        sp.filterClass = FilterClass::IIR;
        sp.bandType = FilterBandType::Bandpass;
        sp.iirProto = IirPrototype::Butterworth;
        sp.sampleRateHz = sampleRateHz;
        sp.cutoffLowHz = 250.0;
        sp.cutoffHighHz = std::min(3800.0, 0.45 * sampleRateHz);
        sp.order = 4;
        const auto filt = FilterDesigner::design(sp);
        res.cleaned = FilterDesigner::applyFilter(filt, primary);
    }

    const auto specBefore = FftEngine::computeSpectrum(primary, sampleRateHz, FftWindow::Hann);
    const auto specAfter = FftEngine::computeSpectrum(res.cleaned, sampleRateHz, FftWindow::Hann);
    res.snrImprovementDb = specAfter.snrDb - specBefore.snrDb;
    return res;
}

bool writeWav16(const std::string &filePath,
                const std::vector<std::vector<double>> &channels,
                int sampleRateHz) {
    if (channels.empty() || channels[0].empty() || sampleRateHz <= 0) return false;
    const std::uint16_t numChannels = static_cast<std::uint16_t>(channels.size());
    const std::uint32_t numSamples = static_cast<std::uint32_t>(channels[0].size());
    const std::uint16_t bitsPerSample = 16;
    const std::uint32_t dataBytes = numSamples * numChannels * (bitsPerSample / 8);
    const std::uint32_t chunkSize = 36 + dataBytes;
    const std::uint32_t byteRate = static_cast<std::uint32_t>(sampleRateHz) * numChannels * (bitsPerSample / 8);
    const std::uint16_t blockAlign = numChannels * (bitsPerSample / 8);

    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;

    auto writeU32 = [&](std::uint32_t v) { f.write(reinterpret_cast<const char *>(&v), 4); };
    auto writeU16 = [&](std::uint16_t v) { f.write(reinterpret_cast<const char *>(&v), 2); };

    f.write("RIFF", 4);
    writeU32(chunkSize);
    f.write("WAVEfmt ", 8);
    writeU32(16);
    writeU16(1); // PCM
    writeU16(numChannels);
    writeU32(static_cast<std::uint32_t>(sampleRateHz));
    writeU32(byteRate);
    writeU16(blockAlign);
    writeU16(bitsPerSample);
    f.write("data", 4);
    writeU32(dataBytes);

    for (std::uint32_t n = 0; n < numSamples; ++n) {
        for (std::uint16_t ch = 0; ch < numChannels; ++ch) {
            const double sample = (n < channels[ch].size()) ? channels[ch][n] : 0.0;
            const std::int16_t pcm = static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0, 1.0) * 32767.0));
            f.write(reinterpret_cast<const char *>(&pcm), 2);
        }
    }
    return f.good();
}

} // namespace emb::dsp
