#include "dsp/AudioDsp.h"
#include "dsp/FftEngine.h"
#include "dsp/FilterDesign.h"

#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <numbers>

using namespace emb::dsp;

class EmbDspTest : public QObject {
    Q_OBJECT

private slots:
    void testFirLowpassResponseAndQuantization() {
        FilterSpec spec;
        spec.filterClass = FilterClass::FIR;
        spec.bandType = FilterBandType::Lowpass;
        spec.firWindow = FirWindowType::Kaiser;
        spec.kaiserBeta = 6.0;
        spec.sampleRateHz = 1000.0;
        spec.cutoffLowHz = 100.0;
        spec.order = 51;

        const auto ideal = FilterDesigner::design(spec);
        QVERIFY(ideal.isStable);
        QCOMPARE(ideal.firTaps.size(), std::size_t{51});
        QVERIFY2(ideal.zeros.size() >= 40, "Eigen companion-matrix solver should produce FIR Z-plane zeros");

        // Passband near DC (~0 dB), stopband at 350 Hz (< -45 dB)
        const double dcGainDb = 20.0 * std::log10(std::abs(FilterDesigner::evaluateAt(ideal, 0.0)));
        const double stopW = 2.0 * std::numbers::pi * 350.0 / 1000.0;
        const double stopGainDb = 20.0 * std::log10(std::max(1e-7, std::abs(FilterDesigner::evaluateAt(ideal, stopW))));
        QVERIFY(std::abs(dcGainDb) < 0.2);
        QVERIFY(stopGainDb < -45.0);

        const auto q15 = FilterDesigner::quantize(ideal, QuantFormat::Q15);
        QVERIFY(q15.isStable);
        const auto code = FilterDesigner::generateCmsisCode(q15, "test_lp");
        QVERIFY(code.find("arm_fir_init_q15") != std::string::npos);
    }

    void testIirButterworthSosAndNotch() {
        FilterSpec spec;
        spec.filterClass = FilterClass::IIR;
        spec.bandType = FilterBandType::Lowpass;
        spec.iirProto = IirPrototype::Butterworth;
        spec.sampleRateHz = 2000.0;
        spec.cutoffLowHz = 200.0;
        spec.order = 4;

        const auto filt = FilterDesigner::design(spec);
        QVERIFY(filt.isStable);
        QVERIFY(filt.maxPoleRadius < 1.0);
        QCOMPARE(filt.sos.size(), std::size_t{2});

        // 4th-order Butterworth should be -3 dB at fc = 200 Hz!
        const double wc = 2.0 * std::numbers::pi * 200.0 / 2000.0;
        const double magAtFcDb = 20.0 * std::log10(std::abs(FilterDesigner::evaluateAt(filt, wc)));
        QVERIFY2(std::abs(magAtFcDb - (-3.01)) < 0.35, qPrintable(QString::number(magAtFcDb)));

        // Notch filter at 60 Hz
        FilterSpec notchSpec = spec;
        notchSpec.bandType = FilterBandType::Notch;
        notchSpec.iirProto = IirPrototype::BiquadRBJ;
        notchSpec.cutoffLowHz = 60.0;
        notchSpec.qFactor = 10.0;
        const auto notch = FilterDesigner::design(notchSpec);
        QVERIFY(notch.isStable);
        const double w60 = 2.0 * std::numbers::pi * 60.0 / 2000.0;
        const double magAt60 = std::abs(FilterDesigner::evaluateAt(notch, w60));
        QVERIFY(magAt60 < 1e-4);
    }

    void testFftPeakFrequencyDetection() {
        constexpr double fs = 16000.0;
        constexpr double fTone = 1250.0;
        constexpr std::size_t N = 1024;
        std::vector<double> x(N);
        for (std::size_t n = 0; n < N; ++n) {
            x[n] = 0.8 * std::sin(2.0 * std::numbers::pi * fTone * static_cast<double>(n) / fs);
        }
        const auto spec = FftEngine::computeSpectrum(x, fs, FftWindow::Hann);
        QVERIFY(std::abs(spec.peakFreqHz - fTone) <= (fs / N));
        QVERIFY(spec.snrDb > 30.0);
    }

    void testDfsdmCalculatorOverflowDetection() {
        // 2048 kHz / (128 * 1) = 16000 Hz; Sinc3 with FOSR=128 -> 3*7 + 1 = 22 bits -> safe at shift 0
        const auto safe = DfsdmCalculator::analyze(2048, 3, 128, 1, 0);
        QCOMPARE(safe.outputSampleRateHz, 16000.0);
        QVERIFY(!safe.overflowRisk);

        // Sinc4 with FOSR=128 -> 4*7 + 1 = 29 bits -> overflow at shift 0, safe at shift 5
        const auto ovf = DfsdmCalculator::analyze(2048, 4, 128, 1, 0);
        QVERIFY(ovf.overflowRisk);
        QVERIFY(ovf.recommendedBitShift >= 5);
        const auto fixed = DfsdmCalculator::analyze(2048, 4, 128, 1, ovf.recommendedBitShift);
        QVERIFY(!fixed.overflowRisk);
    }

    void testSrpPhatDirectionalAudioMappingAccuracy() {
        const auto mics = DoaEstimator::presetGeometry(ArrayPreset::Circular4, 45.0);
        constexpr double fs = 16000.0;
        constexpr double targetDeg = 132.0;

        const auto frame = DoaEstimator::simulateMicArrayFrame(mics, fs, 1024, targetDeg, 0.05, 0.0);
        const auto doa = DoaEstimator::estimateSrpPhat(frame, mics, fs);

        double err = std::abs(doa.estimatedAzimuthDeg - targetDeg);
        if (err > 180.0) err = 360.0 - err;
        QVERIFY2(err <= 4.0, qPrintable(QStringLiteral("Est=%1 deg, Target=%2 deg").arg(doa.estimatedAzimuthDeg).arg(targetDeg)));
        QVERIFY(doa.confidence > 0.3);
    }

    void testNoiseCancellationAndWavExport() {
        constexpr double fs = 16000.0;
        constexpr std::size_t N = 1024;
        std::vector<double> clean(N), noise(N), primary(N);
        for (std::size_t n = 0; n < N; ++n) {
            const double t = static_cast<double>(n) / fs;
            clean[n] = 0.5 * std::sin(2.0 * std::numbers::pi * 1000.0 * t);
            noise[n] = 0.4 * std::sin(2.0 * std::numbers::pi * 320.0 * t)
                     + 0.3 * std::cos(2.0 * std::numbers::pi * 4200.0 * t);
            primary[n] = clean[n] + noise[n];
        }

        const auto nlms = NoiseCanceller::process(primary, noise, fs, NoiseAlgo::NlmsAdaptive, 16, 0.2);
        QVERIFY(nlms.snrImprovementDb > 3.0);

        const auto rls = NoiseCanceller::process(primary, noise, fs, NoiseAlgo::RlsAdaptive, 16, 0.2);
        QVERIFY2(rls.snrImprovementDb > 5.0, qPrintable(QString::number(rls.snrImprovementDb)));

        QTemporaryDir tmp;
        const std::string wavPath = (tmp.path() + QStringLiteral("/test.wav")).toStdString();
        QVERIFY(writeWav16(wavPath, {primary, nlms.cleaned}, 16000));
        QVERIFY(QFileInfo(QString::fromStdString(wavPath)).size() > 44);
    }
};

QTEST_MAIN(EmbDspTest)
#include "test_dsp.moc"
