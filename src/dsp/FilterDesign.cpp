#include "dsp/FilterDesign.h"

#include <Eigen/Dense>
#include <Eigen/Eigenvalues>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>

namespace emb::dsp {

namespace {
constexpr double kPi = std::numbers::pi;

double besselI0(double x) {
    double sum = 1.0;
    double term = 1.0;
    const double halfX = 0.5 * x;
    for (int k = 1; k <= 25; ++k) {
        term *= (halfX / static_cast<double>(k)) * (halfX / static_cast<double>(k));
        sum += term;
        if (term < 1e-15 * sum) break;
    }
    return sum;
}

double windowValue(FirWindowType type, int n, int N, double kaiserBeta) {
    if (N <= 1) return 1.0;
    const double x = static_cast<double>(n) / static_cast<double>(N - 1);
    switch (type) {
    case FirWindowType::Rectangular: return 1.0;
    case FirWindowType::Hann: return 0.5 - 0.5 * std::cos(2.0 * kPi * x);
    case FirWindowType::Hamming: return 0.54 - 0.46 * std::cos(2.0 * kPi * x);
    case FirWindowType::Blackman:
        return 0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x);
    case FirWindowType::Kaiser: {
        const double t = 2.0 * x - 1.0;
        const double arg = kaiserBeta * std::sqrt(std::max(0.0, 1.0 - t * t));
        return besselI0(arg) / besselI0(kaiserBeta);
    }
    }
    return 1.0;
}

double sinc(double x) {
    if (std::abs(x) < 1e-12) return 1.0;
    return std::sin(kPi * x) / (kPi * x);
}

void addQuadraticRoots(double c2, double c1, double c0, std::vector<std::complex<double>> &out) {
    if (std::abs(c2) < 1e-14) {
        if (std::abs(c1) > 1e-14) {
            out.emplace_back(-c0 / c1, 0.0);
        }
        return;
    }
    const double disc = c1 * c1 - 4.0 * c2 * c0;
    if (disc >= 0.0) {
        const double s = std::sqrt(disc);
        out.emplace_back((-c1 + s) / (2.0 * c2), 0.0);
        out.emplace_back((-c1 - s) / (2.0 * c2), 0.0);
    } else {
        const double s = std::sqrt(-disc);
        out.emplace_back(-c1 / (2.0 * c2), s / (2.0 * c2));
        out.emplace_back(-c1 / (2.0 * c2), -s / (2.0 * c2));
    }
}

void populatePolesZeros(FilterDesignResult &res) {
    res.poles.clear();
    res.zeros.clear();
    res.maxPoleRadius = 0.0;
    res.isStable = true;

    if (res.spec.filterClass == FilterClass::FIR) {
        // FIR is unconditionally stable (poles at z = 0)
        res.poles.emplace_back(0.0, 0.0);
        res.maxPoleRadius = 0.0;
        res.isStable = true;

        // Compute exact FIR Z-plane zeros via Eigen companion-matrix eigenvalues
        const auto &h = res.firTaps;
        int firstNz = 0;
        int lastNz = static_cast<int>(h.size()) - 1;
        while (firstNz < lastNz && std::abs(h[static_cast<std::size_t>(firstNz)]) < 1e-12) ++firstNz;
        while (lastNz > firstNz && std::abs(h[static_cast<std::size_t>(lastNz)]) < 1e-12) --lastNz;
        const int deg = lastNz - firstNz;
        if (deg >= 1 && deg <= 80) {
            Eigen::MatrixXd comp = Eigen::MatrixXd::Zero(deg, deg);
            const double lead = h[static_cast<std::size_t>(firstNz)];
            for (int i = 0; i < deg - 1; ++i) {
                comp(i + 1, i) = 1.0;
            }
            for (int i = 0; i < deg; ++i) {
                comp(0, i) = -h[static_cast<std::size_t>(firstNz + i + 1)] / lead;
            }
            Eigen::EigenSolver<Eigen::MatrixXd> solver(comp, false);
            const auto eigs = solver.eigenvalues();
            for (Eigen::Index i = 0; i < eigs.size(); ++i) {
                const auto z = eigs[i];
                if (std::isfinite(z.real()) && std::isfinite(z.imag()) && std::abs(z) < 5.0) {
                    res.zeros.emplace_back(z.real(), z.imag());
                }
            }
        }
        return;
    }

    for (const auto &s : res.sos) {
        addQuadraticRoots(s[0], s[1], s[2], res.zeros);
        addQuadraticRoots(s[3], s[4], s[5], res.poles);
    }
    for (const auto &p : res.poles) {
        const double r = std::abs(p);
        if (r > res.maxPoleRadius) res.maxPoleRadius = r;
        if (r >= 1.0) res.isStable = false;
    }
}

SosStage bilinearBiquadFromAnalogPole(std::complex<double> p, double omegaC, bool highpass) {
    // Analog section for conjugate pair (p, conj(p)):
    // LP: H(s) = |p|^2 / (s^2 - 2*Re(p)*s + |p|^2)
    // HP: substitute s -> omegaC / s with normalized p (where |p_norm| scaled by omegaC)
    const double re = p.real();
    const double abs2 = std::norm(p);

    double a2 = 1.0, a1 = -2.0 * re, a0 = abs2;
    double b2 = 0.0, b1 = 0.0, b0 = abs2;
    if (highpass) {
        // s -> omegaC^2 / s on already-scaled p gives:
        // numerator: s^2 * abs2 / omegaC^2 -> normalized to unit HF gain: b2=1
        // denominator: abs2*s^2 - 2*re*omegaC^2*s + omegaC^4
        const double w2 = omegaC * omegaC;
        b2 = abs2; b1 = 0.0; b0 = 0.0;
        a2 = abs2;
        a1 = -2.0 * re * w2 / abs2 * abs2; // wait: simpler -> work from normalized prototype!
        (void)a1;
    }
    (void)a2; (void)a0; (void)b2; (void)b1; (void)b0;
    return {1, 0, 0, 1, 0, 0};
}

// Clean bilinear transform of normalized analog prototype pole pair (or single real pole)
// Prototype has unit cutoff (wc = 1 rad/s), then frequency-mapped to warped digital cutoff W = tan(pi*fc/fs)
SosStage designSecondOrderFromNormalizedPair(std::complex<double> pNorm, double W, bool highpass) {
    // Normalized analog denominator: s^2 + alpha*s + beta  (alpha = -2*Re(p), beta = |p|^2)
    const double alpha = -2.0 * pNorm.real();
    const double beta = std::norm(pNorm);

    // Bilinear with s = (1 - z^-1)/(1 + z^-1) (pre-warped K = 1/W for LP, or s_hp = W*(1+z^-1)/(1-z^-1))
    // For LP: s_proto = (1/W) * (1 - z^-1)/(1 + z^-1)
    // Multiply num & den by W^2 * (1 + z^-1)^2:
    //   Den(z) = (1 - z^-1)^2 + alpha*W*(1 - z^-2) + beta*W^2*(1 + z^-1)^2
    //          = (1 + alpha*W + beta*W^2) + (2*beta*W^2 - 2)*z^-1 + (1 - alpha*W + beta*W^2)*z^-2
    //   Num(z) = beta * W^2 * (1 + 2*z^-1 + z^-2)
    if (!highpass) {
        const double W2 = W * W;
        const double d0 = 1.0 + alpha * W + beta * W2;
        const double d1 = 2.0 * (beta * W2 - 1.0);
        const double d2 = 1.0 - alpha * W + beta * W2;
        const double g = (beta * W2) / d0;
        return {g, 2.0 * g, g, 1.0, d1 / d0, d2 / d0};
    }

    // For HP: s_proto = W * (1 + z^-1)/(1 - z^-1)
    // Multiply num & den by (1 - z^-1)^2:
    //   Den(z) = W^2*(1 + z^-1)^2 + alpha*W*(1 - z^-2) + beta*(1 - z^-1)^2
    //          = (beta + alpha*W + W^2) + (2*W^2 - 2*beta)*z^-1 + (beta - alpha*W + W^2)*z^-2
    //   Num(z) = beta * (1 - 2*z^-1 + z^-2)   (unit gain as z -> -1, i.e., Nyquist)
    const double W2 = W * W;
    const double d0 = beta + alpha * W + W2;
    const double d1 = 2.0 * (W2 - beta);
    const double d2 = beta - alpha * W + W2;
    const double g = beta / d0;
    return {g, -2.0 * g, g, 1.0, d1 / d0, d2 / d0};
}

SosStage designFirstOrderFromNormalizedPole(double realPole, double W, bool highpass) {
    // Normalized analog: H(s) = p / (s + p), where p = -realPole > 0
    const double p = -realPole;
    if (!highpass) {
        // s = (1/W)*(1 - z^-1)/(1 + z^-1) -> H(z) = p*W*(1 + z^-1) / ((1 + p*W) + (p*W - 1)*z^-1)
        const double d0 = 1.0 + p * W;
        const double d1 = p * W - 1.0;
        const double g = (p * W) / d0;
        return {g, g, 0.0, 1.0, d1 / d0, 0.0};
    }
    // HP: s = W*(1 + z^-1)/(1 - z^-1) -> H(z) = p*(1 - z^-1) / ((p + W) + (W - p)*z^-1)
    const double d0 = p + W;
    const double d1 = W - p;
    const double g = p / d0;
    return {g, -g, 0.0, 1.0, d1 / d0, 0.0};
}

SosStage designRbjBiquad(FilterBandType type, double fs, double fc, double Q, double gainDb) {
    const double w0 = 2.0 * kPi * std::clamp(fc, 1e-3, 0.499 * fs) / fs;
    const double cosW = std::cos(w0);
    const double sinW = std::sin(w0);
    const double alpha = sinW / (2.0 * std::max(0.1, Q));
    const double A = std::pow(10.0, gainDb / 40.0);

    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (type) {
    case FilterBandType::Lowpass:
        b0 = (1.0 - cosW) * 0.5;
        b1 = 1.0 - cosW;
        b2 = (1.0 - cosW) * 0.5;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha;
        break;
    case FilterBandType::Highpass:
        b0 = (1.0 + cosW) * 0.5;
        b1 = -(1.0 + cosW);
        b2 = (1.0 + cosW) * 0.5;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha;
        break;
    case FilterBandType::Bandpass:
        b0 = alpha;
        b1 = 0.0;
        b2 = -alpha;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha;
        break;
    case FilterBandType::Bandstop:
    case FilterBandType::Notch:
        b0 = 1.0;
        b1 = -2.0 * cosW;
        b2 = 1.0;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha;
        break;
    case FilterBandType::PeakingEQ:
        b0 = 1.0 + alpha * A;
        b1 = -2.0 * cosW;
        b2 = 1.0 - alpha * A;
        a0 = 1.0 + alpha / A;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha / A;
        break;
    }
    return {b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0};
}

} // namespace

FilterDesignResult FilterDesigner::design(const FilterSpec &inputSpec) {
    FilterDesignResult res;
    res.spec = inputSpec;
    const double fs = std::max(1.0, res.spec.sampleRateHz);
    const double nyq = 0.5 * fs;
    const double fc1 = std::clamp(res.spec.cutoffLowHz, 0.001 * nyq, 0.99 * nyq);
    const double fc2 = std::clamp(res.spec.cutoffHighHz, fc1 + 0.001 * nyq, 0.995 * nyq);

    // ---- FIR Windowed-Sinc Design ----
    if (res.spec.filterClass == FilterClass::FIR) {
        int N = std::clamp(res.spec.order, 3, 513);
        if ((N % 2) == 0 && (res.spec.bandType == FilterBandType::Highpass ||
                             res.spec.bandType == FilterBandType::Bandstop ||
                             res.spec.bandType == FilterBandType::Notch)) {
            ++N; // Type-I linear phase requires odd tap count for HP/BS
        }
        res.spec.order = N;
        res.firTaps.resize(static_cast<std::size_t>(N), 0.0);

        const double M = 0.5 * static_cast<double>(N - 1);
        const double f1 = fc1 / fs;
        const double f2 = fc2 / fs;

        for (int n = 0; n < N; ++n) {
            const double k = static_cast<double>(n) - M;
            const double w = windowValue(res.spec.firWindow, n, N, res.spec.kaiserBeta);
            double h = 0.0;
            switch (res.spec.bandType) {
            case FilterBandType::Lowpass:
                h = 2.0 * f1 * sinc(2.0 * f1 * k);
                break;
            case FilterBandType::Highpass:
                h = ((std::abs(k) < 1e-12) ? 1.0 : 0.0) - 2.0 * f1 * sinc(2.0 * f1 * k);
                break;
            case FilterBandType::Bandpass:
                h = 2.0 * f2 * sinc(2.0 * f2 * k) - 2.0 * f1 * sinc(2.0 * f1 * k);
                break;
            case FilterBandType::Bandstop:
            case FilterBandType::Notch:
                h = ((std::abs(k) < 1e-12) ? 1.0 : 0.0)
                    - (2.0 * f2 * sinc(2.0 * f2 * k) - 2.0 * f1 * sinc(2.0 * f1 * k));
                break;
            case FilterBandType::PeakingEQ:
                h = 2.0 * f1 * sinc(2.0 * f1 * k);
                break;
            }
            res.firTaps[static_cast<std::size_t>(n)] = h * w;
        }

        // Normalize gain at reference frequency (DC for LP/BS, Nyquist for HP, center for BP)
        double refNormRad = 0.0;
        if (res.spec.bandType == FilterBandType::Highpass) refNormRad = kPi;
        else if (res.spec.bandType == FilterBandType::Bandpass) refNormRad = kPi * (f1 + f2);

        const double gain = std::abs(evaluateAt(res, refNormRad));
        if (gain > 1e-9) {
            for (double &b : res.firTaps) b /= gain;
        }

        populatePolesZeros(res);
        return res;
    }

    // ---- IIR SOS Design ----
    if (res.spec.iirProto == IirPrototype::BiquadRBJ ||
        res.spec.bandType == FilterBandType::Notch ||
        res.spec.bandType == FilterBandType::PeakingEQ) {
        res.sos.push_back(designRbjBiquad(res.spec.bandType, fs, fc1, res.spec.qFactor, res.spec.gainDb));
        populatePolesZeros(res);
        return res;
    }

    const int order = std::clamp(res.spec.order, 1, 12);
    res.spec.order = order;

    // Collect normalized analog prototype poles in left half-plane
    std::vector<std::complex<double>> protoPoles;
    const double eps = (res.spec.iirProto == IirPrototype::Chebyshev1)
                           ? std::sqrt(std::max(1e-6, std::pow(10.0, res.spec.passbandRippleDb / 10.0) - 1.0))
                           : 1.0;
    const double asinhInv = (res.spec.iirProto == IirPrototype::Chebyshev1)
                                ? std::asinh(1.0 / eps) / static_cast<double>(order)
                                : 0.0;

    for (int k = 1; k <= order; ++k) {
        const double theta = kPi * (2.0 * k - 1.0) / (2.0 * order);
        if (res.spec.iirProto == IirPrototype::Chebyshev1) {
            protoPoles.emplace_back(-std::sinh(asinhInv) * std::sin(theta),
                                    std::cosh(asinhInv) * std::cos(theta));
        } else {
            protoPoles.emplace_back(-std::sin(theta), std::cos(theta));
        }
    }

    auto buildLowOrHighSos = [&](double cutoffHz, bool isHighpass) {
        const double W = std::tan(kPi * cutoffHz / fs);
        const int pairs = order / 2;
        for (int i = 0; i < pairs; ++i) {
            res.sos.push_back(designSecondOrderFromNormalizedPair(protoPoles[static_cast<std::size_t>(i)], W, isHighpass));
        }
        if ((order % 2) == 1) {
            const auto &midPole = protoPoles[static_cast<std::size_t>(pairs)];
            res.sos.push_back(designFirstOrderFromNormalizedPole(midPole.real(), W, isHighpass));
        }
    };

    if (res.spec.bandType == FilterBandType::Lowpass) {
        buildLowOrHighSos(fc1, false);
    } else if (res.spec.bandType == FilterBandType::Highpass) {
        buildLowOrHighSos(fc1, true);
    } else if (res.spec.bandType == FilterBandType::Bandpass) {
        // Cascade HP(fc1) + LP(fc2) for unconditionally stable SOS bandpass
        buildLowOrHighSos(fc1, true);
        buildLowOrHighSos(fc2, false);
    } else {
        // Bandstop via cascaded notch biquads across [fc1, fc2]
        const double f0 = std::sqrt(fc1 * fc2);
        const double bw = std::max(1.0, fc2 - fc1);
        const double Q = f0 / bw;
        const int stages = std::max(1, order / 2);
        for (int s = 0; s < stages; ++s) {
            res.sos.push_back(designRbjBiquad(FilterBandType::Notch, fs, f0, Q, 0.0));
        }
    }

    // Even-order Chebyshev I has DC gain = 1/sqrt(1+eps^2); normalize passband peak if needed
    if (res.spec.iirProto == IirPrototype::Chebyshev1 && (order % 2) == 0 && !res.sos.empty() &&
        (res.spec.bandType == FilterBandType::Lowpass || res.spec.bandType == FilterBandType::Highpass)) {
        const double dcScale = 1.0 / std::sqrt(1.0 + eps * eps);
        res.sos[0][0] *= dcScale;
        res.sos[0][1] *= dcScale;
        res.sos[0][2] *= dcScale;
    }

    populatePolesZeros(res);
    return res;
}

FilterDesignResult FilterDesigner::quantize(const FilterDesignResult &ideal, QuantFormat fmt) {
    FilterDesignResult q = ideal;
    q.spec.quantFormat = fmt;
    if (fmt == QuantFormat::Double) return q;

    if (fmt == QuantFormat::Float32) {
        for (double &b : q.firTaps) b = static_cast<double>(static_cast<float>(b));
        for (auto &s : q.sos) {
            for (double &c : s) c = static_cast<double>(static_cast<float>(c));
            s[3] = 1.0;
        }
        populatePolesZeros(q);
        return q;
    }

    // Determine power-of-2 headroom shift so max |coeff| fits in [-1, 1)
    double maxAbs = 0.0;
    for (double b : q.firTaps) maxAbs = std::max(maxAbs, std::abs(b));
    for (const auto &s : q.sos) {
        for (int i = 0; i < 6; ++i) {
            if (i == 3) continue;
            maxAbs = std::max(maxAbs, std::abs(s[static_cast<std::size_t>(i)]));
        }
    }

    int shift = 0;
    while ((maxAbs / static_cast<double>(1 << shift)) >= 0.9999 && shift < 8) {
        ++shift;
    }
    q.qPostShift = shift;
    const double scale = static_cast<double>(1 << shift);
    const double maxInt = (fmt == QuantFormat::Q15) ? 32768.0 : 2147483648.0;

    auto quantVal = [&](double v) -> double {
        const double scaled = std::clamp(v / scale, -1.0, 1.0 - 1.0 / maxInt);
        const double rounded = std::round(scaled * maxInt) / maxInt;
        return rounded * scale;
    };

    for (double &b : q.firTaps) b = quantVal(b);
    for (auto &s : q.sos) {
        s[0] = quantVal(s[0]);
        s[1] = quantVal(s[1]);
        s[2] = quantVal(s[2]);
        s[3] = 1.0;
        s[4] = quantVal(s[4]);
        s[5] = quantVal(s[5]);
    }
    populatePolesZeros(q);
    return q;
}

std::complex<double> FilterDesigner::evaluateAt(const FilterDesignResult &filter, double normFreqRad) {
    const std::complex<double> zInv = std::polar(1.0, -normFreqRad);
    const std::complex<double> zInv2 = zInv * zInv;

    if (filter.spec.filterClass == FilterClass::FIR) {
        std::complex<double> acc(0.0, 0.0);
        std::complex<double> zPow(1.0, 0.0);
        for (double b : filter.firTaps) {
            acc += b * zPow;
            zPow *= zInv;
        }
        return acc;
    }

    std::complex<double> H(1.0, 0.0);
    for (const auto &s : filter.sos) {
        const std::complex<double> num = s[0] + s[1] * zInv + s[2] * zInv2;
        const std::complex<double> den = s[3] + s[4] * zInv + s[5] * zInv2;
        if (std::abs(den) > 1e-15) {
            H *= (num / den);
        }
    }
    return H;
}

FrequencyResponse FilterDesigner::computeFrequencyResponse(const FilterDesignResult &filter, int numPoints) {
    FrequencyResponse resp;
    const int N = std::max(32, numPoints);
    resp.freqHz.resize(static_cast<std::size_t>(N));
    resp.magDb.resize(static_cast<std::size_t>(N));
    resp.phaseDeg.resize(static_cast<std::size_t>(N));
    resp.groupDelaySamples.resize(static_cast<std::size_t>(N));

    const double fs = std::max(1.0, filter.spec.sampleRateHz);
    std::vector<double> phaseRad(static_cast<std::size_t>(N));

    for (int i = 0; i < N; ++i) {
        const double frac = static_cast<double>(i) / static_cast<double>(N - 1);
        const double w = frac * kPi;
        resp.freqHz[static_cast<std::size_t>(i)] = frac * 0.5 * fs;

        const auto H = evaluateAt(filter, w);
        const double mag = std::max(1e-7, std::abs(H)); // floor at -140 dB
        resp.magDb[static_cast<std::size_t>(i)] = 20.0 * std::log10(mag);
        phaseRad[static_cast<std::size_t>(i)] = std::arg(H);
    }

    // Phase unwrapping
    for (int i = 1; i < N; ++i) {
        double diff = phaseRad[static_cast<std::size_t>(i)] - phaseRad[static_cast<std::size_t>(i - 1)];
        while (diff > kPi) {
            phaseRad[static_cast<std::size_t>(i)] -= 2.0 * kPi;
            diff -= 2.0 * kPi;
        }
        while (diff < -kPi) {
            phaseRad[static_cast<std::size_t>(i)] += 2.0 * kPi;
            diff += 2.0 * kPi;
        }
    }

    const double dw = kPi / static_cast<double>(N - 1);
    for (int i = 0; i < N; ++i) {
        resp.phaseDeg[static_cast<std::size_t>(i)] = phaseRad[static_cast<std::size_t>(i)] * (180.0 / kPi);
        double dphi = 0.0;
        if (i == 0) dphi = (phaseRad[1] - phaseRad[0]) / dw;
        else if (i == N - 1) dphi = (phaseRad[static_cast<std::size_t>(N - 1)] - phaseRad[static_cast<std::size_t>(N - 2)]) / dw;
        else dphi = (phaseRad[static_cast<std::size_t>(i + 1)] - phaseRad[static_cast<std::size_t>(i - 1)]) / (2.0 * dw);
        resp.groupDelaySamples[static_cast<std::size_t>(i)] = -dphi;
    }

    return resp;
}

std::vector<double> FilterDesigner::applyFilter(const FilterDesignResult &filter, const std::vector<double> &input) {
    const std::size_t N = input.size();
    std::vector<double> y(N, 0.0);
    if (N == 0) return y;

    if (filter.spec.filterClass == FilterClass::FIR) {
        const auto &h = filter.firTaps;
        const std::size_t M = h.size();
        if (M == 0) return y;
        Eigen::VectorXd hRev(static_cast<Eigen::Index>(M));
        for (std::size_t k = 0; k < M; ++k) {
            hRev[static_cast<Eigen::Index>(k)] = h[M - 1 - k];
        }
        Eigen::Map<const Eigen::VectorXd> xVec(input.data(), static_cast<Eigen::Index>(N));
        for (std::size_t n = 0; n < N; ++n) {
            if (n + 1 >= M) {
                y[n] = xVec.segment(static_cast<Eigen::Index>(n + 1 - M), static_cast<Eigen::Index>(M)).dot(hRev);
            } else {
                const Eigen::Index len = static_cast<Eigen::Index>(n + 1);
                y[n] = xVec.head(len).dot(hRev.tail(len));
            }
        }
        return y;
    }

    // IIR Direct Form II Transposed cascade of SOS stages
    y = input;
    for (const auto &s : filter.sos) {
        double z1 = 0.0, z2 = 0.0;
        const double b0 = s[0], b1 = s[1], b2 = s[2], a1 = s[4], a2 = s[5];
        for (std::size_t n = 0; n < N; ++n) {
            const double x = y[n];
            const double out = b0 * x + z1;
            z1 = b1 * x - a1 * out + z2;
            z2 = b2 * x - a2 * out;
            y[n] = out;
        }
    }
    return y;
}

std::vector<double> FilterDesigner::computeImpulseResponse(const FilterDesignResult &filter, int length) {
    std::vector<double> imp(static_cast<std::size_t>(std::max(16, length)), 0.0);
    imp[0] = 1.0;
    return applyFilter(filter, imp);
}

std::vector<double> FilterDesigner::computeStepResponse(const FilterDesignResult &filter, int length) {
    std::vector<double> step(static_cast<std::size_t>(std::max(16, length)), 1.0);
    return applyFilter(filter, step);
}

std::string FilterDesigner::generateCmsisCode(const FilterDesignResult &filter, const std::string &symbolPrefix) {
    std::ostringstream oss;
    oss << "/* Auto-generated by EmbWorkbench Filter Lab\n"
        << " * Sample Rate: " << filter.spec.sampleRateHz << " Hz | Cutoff: "
        << filter.spec.cutoffLowHz << " Hz\n"
        << " * Stability: " << (filter.isStable ? "STABLE" : "UNSTABLE")
        << " (max |p| = " << std::fixed << std::setprecision(5) << filter.maxPoleRadius << ")\n"
        << " */\n#pragma once\n#include <stdint.h>\n#include \"arm_math.h\"\n\n";

    if (filter.spec.filterClass == FilterClass::FIR) {
        oss << "#define " << symbolPrefix << "_NUM_TAPS " << filter.firTaps.size() << "u\n\n";
        if (filter.spec.quantFormat == QuantFormat::Q15) {
            oss << "static const q15_t " << symbolPrefix << "_coeffs[" << filter.firTaps.size() << "] = {\n    ";
            for (std::size_t i = 0; i < filter.firTaps.size(); ++i) {
                const long v = std::lround(std::clamp(filter.firTaps[i], -1.0, 0.999969) * 32768.0);
                oss << v << (i + 1 < filter.firTaps.size() ? ", " : "");
                if ((i + 1) % 8 == 0 && i + 1 < filter.firTaps.size()) oss << "\n    ";
            }
            oss << "\n};\n/* CMSIS-DSP init: arm_fir_init_q15(&S, " << symbolPrefix << "_NUM_TAPS, (q15_t*)"
                << symbolPrefix << "_coeffs, stateBuf, blockSize); */\n";
        } else {
            oss << "static const float32_t " << symbolPrefix << "_coeffs[" << filter.firTaps.size() << "] = {\n    ";
            oss << std::setprecision(8);
            for (std::size_t i = 0; i < filter.firTaps.size(); ++i) {
                oss << filter.firTaps[i] << "f" << (i + 1 < filter.firTaps.size() ? ", " : "");
                if ((i + 1) % 4 == 0 && i + 1 < filter.firTaps.size()) oss << "\n    ";
            }
            oss << "\n};\n/* CMSIS-DSP init: arm_fir_init_f32(&S, " << symbolPrefix << "_NUM_TAPS, (float32_t*)"
                << symbolPrefix << "_coeffs, stateBuf, blockSize); */\n";
        }
        return oss.str();
    }

    // IIR SOS -> CMSIS-DSP biquad cascade DF1 expects {b0, b1, b2, -a1, -a2} per stage!
    oss << "#define " << symbolPrefix << "_NUM_STAGES " << filter.sos.size() << "u\n"
        << "#define " << symbolPrefix << "_POST_SHIFT " << filter.qPostShift << "\n"
        << "/* CMSIS-DSP DF1 layout per stage: {b0, b1, b2, -a1, -a2} */\n";

    oss << "static const float32_t " << symbolPrefix << "_sos_f32[" << (filter.sos.size() * 5) << "] = {\n";
    oss << std::setprecision(8);
    for (std::size_t i = 0; i < filter.sos.size(); ++i) {
        const auto &s = filter.sos[i];
        oss << "    " << s[0] << "f, " << s[1] << "f, " << s[2] << "f, "
            << (-s[4]) << "f, " << (-s[5]) << "f"
            << (i + 1 < filter.sos.size() ? "," : "") << " /* Stage " << i << " */\n";
    }
    oss << "};\n/* CMSIS-DSP init: arm_biquad_cascade_df1_init_f32(&S, " << symbolPrefix
        << "_NUM_STAGES, (float32_t*)" << symbolPrefix << "_sos_f32, stateBuf); */\n";
    return oss.str();
}

} // namespace emb::dsp
