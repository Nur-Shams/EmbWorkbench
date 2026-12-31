#include "views/DfsdmAudioView.h"

#include "core/EmbeddedControlProtocol.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QSplitter>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace emb {

namespace {
// Inferno-inspired perceptual thermal colormap LUT (256 entries)
const std::array<QRgb, 256> &thermalLut() {
    static const auto lut = []() {
        std::array<QRgb, 256> table{};
        struct Stop {
            double t;
            int r, g, b;
        };
        static constexpr Stop stops[] = {
            {0.00, 10, 8, 22},
            {0.20, 56, 15, 110},
            {0.42, 140, 32, 108},
            {0.64, 212, 72, 66},
            {0.84, 249, 155, 36},
            {1.00, 252, 252, 180},
        };
        for (int i = 0; i < 256; ++i) {
            const double t = i / 255.0;
            const Stop *a = &stops[0];
            const Stop *b = &stops[5];
            for (int k = 0; k < 5; ++k) {
                if (t >= stops[k].t && t <= stops[k + 1].t) {
                    a = &stops[k];
                    b = &stops[k + 1];
                    break;
                }
            }
            const double span = std::max(1e-6, b->t - a->t);
            const double f = std::clamp((t - a->t) / span, 0.0, 1.0);
            const int r = static_cast<int>(a->r + (b->r - a->r) * f);
            const int g = static_cast<int>(a->g + (b->g - a->g) * f);
            const int bl = static_cast<int>(a->b + (b->b - a->b) * f);
            table[static_cast<std::size_t>(i)] = qRgb(r, g, bl);
        }
        return table;
    }();
    return lut;
}

QRgb mapThermal(double norm01) {
    const int idx = std::clamp(static_cast<int>(norm01 * 255.0), 0, 255);
    return thermalLut()[static_cast<std::size_t>(idx)];
}
} // namespace

// ============================================================================
// PolarDoaWidget — 360-degree Directional Audio Source Radar
// ============================================================================
PolarDoaWidget::PolarDoaWidget(QWidget *parent) : QWidget(parent) {
    setMinimumSize(240, 210);
}

void PolarDoaWidget::setDoaData(const dsp::DoaResult &doa,
                               const std::vector<dsp::MicPosition> &mics,
                               double steerAngleDeg) {
    doa_ = doa;
    mics_ = mics;
    steerAngleDeg_ = steerAngleDeg;
    update();
}

void PolarDoaWidget::setDarkTheme(bool isDark) {
    isDark_ = isDark;
    update();
}

void PolarDoaWidget::setAntialiasing(bool enabled) {
    antialiasing_ = enabled;
    update();
}

void PolarDoaWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, antialiasing_);

    const QColor bg = isDark_ ? QColor(0x1e, 0x20, 0x24) : QColor(0xff, 0xff, 0xff);
    const QColor borderCol = isDark_ ? QColor(0x32, 0x36, 0x3f) : QColor(0xd5, 0xd8, 0xdf);
    const QColor gridCol = isDark_ ? QColor(0x3a, 0x3e, 0x48) : QColor(0xd8, 0xd8, 0xd8);
    const QColor textCol = isDark_ ? QColor(0xd4, 0xd7, 0xde) : QColor(0x33, 0x33, 0x33);
    p.fillRect(rect(), bg);
    p.setPen(borderCol);
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    const double side = std::min(width() - 52.0, height() - 88.0);
    if (side < 50.0) return;
    const double R = side * 0.5;
    const QPointF center(width() * 0.5, height() * 0.5 + 1.0);

    // Title
    p.setPen(textCol);
    QFont f = font();
    f.setPointSize(8);
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRectF(0, 4, width(), 18), Qt::AlignCenter,
               QStringLiteral("Directional Audio Source Map (SRP-PHAT 360°)"));

    // Concentric range circles & radial spokes
    p.setPen(QPen(gridCol, 1.0));
    for (int ring = 1; ring <= 4; ++ring) {
        const double r = R * (ring / 4.0);
        p.drawEllipse(center, r, r);
    }
    f.setBold(false);
    f.setPointSize(8);
    p.setFont(f);
    for (int deg = 0; deg < 360; deg += 45) {
        const double rad = deg * std::numbers::pi / 180.0;
        const QPointF edge(center.x() + R * std::cos(rad), center.y() - R * std::sin(rad));
        p.setPen(QPen(gridCol, 1.0, Qt::DotLine));
        p.drawLine(center, edge);

        const QPointF lblPos(center.x() + (R + 13.0) * std::cos(rad),
                             center.y() - (R + 13.0) * std::sin(rad));
        p.setPen(textCol);
        p.drawText(QRectF(lblPos.x() - 16, lblPos.y() - 7, 32, 14), Qt::AlignCenter,
                   QStringLiteral("%1°").arg(deg));
    }

    // SRP-PHAT spatial energy polygon
    if (!doa_.anglesDeg.empty() && doa_.anglesDeg.size() == doa_.spatialPower.size()) {
        QPainterPath lobe;
        for (std::size_t i = 0; i < doa_.anglesDeg.size(); ++i) {
            const double rad = doa_.anglesDeg[i] * std::numbers::pi / 180.0;
            const double r = R * (0.14 + 0.86 * doa_.spatialPower[i]);
            const QPointF pt(center.x() + r * std::cos(rad), center.y() - r * std::sin(rad));
            if (i == 0) lobe.moveTo(pt);
            else lobe.lineTo(pt);
        }
        lobe.closeSubpath();
        p.setBrush(QColor(79, 193, 255, 65));
        p.setPen(QPen(QColor(0x4f, 0xc1, 0xff), 1.8));
        p.drawPath(lobe);

        // Peak azimuth vector
        const double peakRad = doa_.estimatedAzimuthDeg * std::numbers::pi / 180.0;
        const QPointF peakPt(center.x() + R * 0.96 * std::cos(peakRad),
                             center.y() - R * 0.96 * std::sin(peakRad));
        p.setPen(QPen(QColor(0x4e, 0xc9, 0xb0), 2.5));
        p.drawLine(center, peakPt);
        p.setBrush(QColor(0x4e, 0xc9, 0xb0));
        p.drawEllipse(peakPt, 4.5, 4.5);
    }

    // MEMS microphone array dots at center
    double maxMicR = 1.0;
    for (const auto &m : mics_) maxMicR = std::max(maxMicR, std::hypot(m.xMm, m.yMm));
    p.setBrush(QColor(0xdc, 0xdc, 0xaa));
    p.setPen(QPen(QColor(0x1e, 0x1e, 0x1e), 1.0));
    for (const auto &m : mics_) {
        const double sx = (m.xMm / maxMicR) * (R * 0.22);
        const double sy = (m.yMm / maxMicR) * (R * 0.22);
        p.drawEllipse(QPointF(center.x() + sx, center.y() - sy), 3.5, 3.5);
    }

    // Bottom readout
    p.setPen(QColor(0x4e, 0xc9, 0xb0));
    f.setBold(true);
    f.setPointSize(8);
    p.setFont(f);
    p.drawText(QRectF(6, height() - 20, width() - 12, 16), Qt::AlignCenter,
               QStringLiteral("Source: %1°  |  Conf: %2%  |  Mics: %3")
                   .arg(doa_.estimatedAzimuthDeg, 0, 'f', 1)
                   .arg(doa_.confidence * 100.0, 0, 'f', 0)
                   .arg(mics_.size()));
}

// ============================================================================
// AcousticHeatmapWidget — 2D Spatial Audio Intensity Heat Map
// ============================================================================
AcousticHeatmapWidget::AcousticHeatmapWidget(QWidget *parent) : QWidget(parent) {
    setMinimumSize(240, 210);
    fieldImg_ = QImage(96, 96, QImage::Format_RGB32);
    fieldImg_.fill(qRgb(10, 8, 22));
}

void AcousticHeatmapWidget::updateField(const dsp::DoaResult &doa,
                                        const std::vector<dsp::MicPosition> &mics,
                                        double peakDb) {
    doa_ = doa;
    mics_ = mics;
    peakDb_ = peakDb;
    rebuildHeatmapImage();
    update();
}

void AcousticHeatmapWidget::setDarkTheme(bool isDark) {
    isDark_ = isDark;
    update();
}

void AcousticHeatmapWidget::setAntialiasing(bool enabled) {
    antialiasing_ = enabled;
    update();
}

void AcousticHeatmapWidget::rebuildHeatmapImage() {
    constexpr int W = 96;
    constexpr int H = 96;
    if (fieldImg_.width() != W || fieldImg_.height() != H) {
        fieldImg_ = QImage(W, H, QImage::Format_RGB32);
    }
    const bool hasDoa = !doa_.spatialPower.empty() && doa_.spatialPower.size() == doa_.anglesDeg.size();
    const std::size_t nAng = doa_.spatialPower.size();

    // Scale acoustic intensity brightness by current dBFS level (-85..0 dBFS -> 0.45..1.0)
    const double levelGain = std::clamp((peakDb_ + 85.0) / 85.0, 0.45, 1.0);
    const double estRad = doa_.estimatedAzimuthDeg * std::numbers::pi / 180.0;
    // Place estimated hotspot at ~62% radius along peak azimuth
    const double hotX = 0.62 * std::cos(estRad);
    const double hotY = 0.62 * std::sin(estRad);

    for (int py = 0; py < H; ++py) {
        auto *scan = reinterpret_cast<QRgb *>(fieldImg_.scanLine(py));
        // Normalized Cartesian coordinates in [-1, 1] (y upward)
        const double ny = 1.0 - (2.0 * py / static_cast<double>(H - 1));
        for (int px = 0; px < W; ++px) {
            const double nx = (2.0 * px / static_cast<double>(W - 1)) - 1.0;
            const double r = std::hypot(nx, ny);
            double angDeg = std::atan2(ny, nx) * 180.0 / std::numbers::pi;
            if (angDeg < 0.0) angDeg += 360.0;

            double angularPower = 0.0;
            if (hasDoa && nAng >= 2) {
                const double pos = (angDeg / 360.0) * static_cast<double>(nAng);
                const std::size_t i0 = static_cast<std::size_t>(std::floor(pos)) % nAng;
                const std::size_t i1 = (i0 + 1) % nAng;
                const double frac = pos - std::floor(pos);
                angularPower = doa_.spatialPower[i0] * (1.0 - frac) + doa_.spatialPower[i1] * frac;
            }

            // Directional beam ray energy with smooth radial propagation envelope
            const double radialEnv = std::exp(-1.15 * (r - 0.55) * (r - 0.55));
            const double beamIntensity = std::pow(std::clamp(angularPower, 0.0, 1.0), 1.35) * (0.28 + 0.72 * radialEnv);

            // Focused acoustic hotspot Gaussian around peak estimated source direction
            const double dx = nx - hotX;
            const double dy = ny - hotY;
            const double hotGauss = std::exp(-(dx * dx + dy * dy) / 0.085) * (0.40 + 0.60 * doa_.confidence);

            // Subtle ambient near-field glow around MEMS array center
            const double centerGlow = 0.12 * std::exp(-(r * r) / 0.08);

            const double total = std::clamp((beamIntensity * 0.78 + hotGauss * 0.52 + centerGlow) * levelGain, 0.0, 1.0);
            scan[px] = mapThermal(total);
        }
    }
}

void AcousticHeatmapWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, antialiasing_);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QColor bg = isDark_ ? QColor(0x1e, 0x20, 0x24) : QColor(0xff, 0xff, 0xff);
    const QColor borderCol = isDark_ ? QColor(0x32, 0x36, 0x3f) : QColor(0xd5, 0xd8, 0xdf);
    const QColor textCol = isDark_ ? QColor(0xd4, 0xd7, 0xde) : QColor(0x33, 0x33, 0x33);
    p.fillRect(rect(), bg);
    p.setPen(borderCol);
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    QFont f = font();
    f.setPointSize(8);
    f.setBold(true);
    p.setFont(f);
    p.setPen(textCol);
    p.drawText(QRectF(0, 4, width(), 18), Qt::AlignCenter,
               QStringLiteral("Audio Intensity Heat Map (2D Acoustic Field)"));

    const int barW = 12;
    const int marginTop = 24;
    const int marginBottom = 22;
    const int marginLeft = 10;
    const int marginRight = 46;
    const QRect mapRect(marginLeft, marginTop,
                        std::max(40, width() - marginLeft - marginRight),
                        std::max(40, height() - marginTop - marginBottom));

    p.drawImage(mapRect, fieldImg_);

    // Subtle Cartesian crosshairs & range ring overlay
    const QPointF c(mapRect.center());
    p.setPen(QPen(QColor(255, 255, 255, 55), 1.0, Qt::DashLine));
    p.drawLine(QPointF(mapRect.left(), c.y()), QPointF(mapRect.right(), c.y()));
    p.drawLine(QPointF(c.x(), mapRect.top()), QPointF(c.x(), mapRect.bottom()));
    p.drawEllipse(c, mapRect.width() * 0.30, mapRect.height() * 0.30);

    // Draw MEMS array markers at center
    double maxMicR = 1.0;
    for (const auto &m : mics_) maxMicR = std::max(maxMicR, std::hypot(m.xMm, m.yMm));
    p.setBrush(QColor(0xdc, 0xdc, 0xaa));
    p.setPen(QPen(Qt::black, 1.0));
    const double micScale = std::min(mapRect.width(), mapRect.height()) * 0.08;
    for (const auto &m : mics_) {
        const double sx = (m.xMm / maxMicR) * micScale;
        const double sy = (m.yMm / maxMicR) * micScale;
        p.drawEllipse(QPointF(c.x() + sx, c.y() - sy), 2.8, 2.8);
    }

    // Estimated peak intensity crosshair
    const double estRad = doa_.estimatedAzimuthDeg * std::numbers::pi / 180.0;
    const QPointF hotPt(c.x() + 0.62 * (mapRect.width() * 0.5) * std::cos(estRad),
                        c.y() - 0.62 * (mapRect.height() * 0.5) * std::sin(estRad));
    p.setPen(QPen(QColor(255, 255, 255, 220), 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(hotPt, 6.0, 6.0);
    p.drawLine(QPointF(hotPt.x() - 9, hotPt.y()), QPointF(hotPt.x() + 9, hotPt.y()));
    p.drawLine(QPointF(hotPt.x(), hotPt.y() - 9), QPointF(hotPt.x(), hotPt.y() + 9));

    p.setPen(borderCol);
    p.drawRect(mapRect);

    // Thermal intensity colorbar on right
    const QRect barRect(mapRect.right() + 6, mapRect.top(), barW, mapRect.height());
    for (int y = 0; y < barRect.height(); ++y) {
        const double norm = 1.0 - static_cast<double>(y) / std::max(1, barRect.height() - 1);
        p.setPen(QColor(mapThermal(norm)));
        p.drawLine(barRect.left(), barRect.top() + y, barRect.right(), barRect.top() + y);
    }
    p.setPen(borderCol);
    p.drawRect(barRect);

    f.setBold(false);
    f.setPointSize(7);
    p.setFont(f);
    p.setPen(textCol);
    p.drawText(QRect(barRect.right() + 2, barRect.top() - 2, 26, 12), Qt::AlignLeft, QStringLiteral("High"));
    p.drawText(QRect(barRect.right() + 2, barRect.center().y() - 6, 26, 12), Qt::AlignLeft, QStringLiteral("Mid"));
    p.drawText(QRect(barRect.right() + 2, barRect.bottom() - 10, 26, 12), Qt::AlignLeft, QStringLiteral("Low"));

    // Bottom HUD
    f.setPointSize(8);
    p.setFont(f);
    p.setPen(QColor(0xf9, 0x9b, 0x24));
    p.drawText(QRectF(6, height() - 19, width() - 12, 16), Qt::AlignCenter,
               QStringLiteral("Peak Intensity: %1 dBFS  |  Hotspot: %2°  |  2m × 2m Field")
                   .arg(peakDb_, 0, 'f', 1)
                   .arg(doa_.estimatedAzimuthDeg, 0, 'f', 1));
}

// ============================================================================
// WaterfallWidget — Fast QImage Spectrogram
// ============================================================================
WaterfallWidget::WaterfallWidget(QWidget *parent) : QWidget(parent) {
    setMinimumHeight(140);
}

void WaterfallWidget::pushSpectrumRow(const std::vector<double> &magDb, double nyquistHz) {
    nyquistHz_ = std::max(100.0, nyquistHz);
    if (magDb.size() < 2) return;
    history_.push_back(magDb);
    while (history_.size() > kMaxRows) history_.pop_front();

    const int nx = static_cast<int>(magDb.size());
    const int ny = static_cast<int>(kMaxRows);
    if (img_.width() != nx || img_.height() != ny) {
        img_ = QImage(nx, ny, QImage::Format_RGB32);
        img_.fill(qRgb(10, 8, 22));
    }
    const int rows = static_cast<int>(history_.size());
    for (int y = 0; y < ny; ++y) {
        auto *scan = reinterpret_cast<QRgb *>(img_.scanLine(ny - 1 - y));
        if (y < rows) {
            const auto &row = history_[static_cast<std::size_t>(rows - 1 - y)];
            const int lim = std::min(nx, static_cast<int>(row.size()));
            for (int x = 0; x < lim; ++x) {
                const double norm = std::clamp((row[static_cast<std::size_t>(x)] + 95.0) / 90.0, 0.0, 1.0);
                scan[x] = mapThermal(norm);
            }
            for (int x = lim; x < nx; ++x) scan[x] = qRgb(10, 8, 22);
        } else {
            for (int x = 0; x < nx; ++x) scan[x] = qRgb(10, 8, 22);
        }
    }
    update();
}

void WaterfallWidget::setDarkTheme(bool isDark) {
    isDark_ = isDark;
    update();
}

void WaterfallWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QColor bg = isDark_ ? QColor(0x1e, 0x20, 0x24) : QColor(0xff, 0xff, 0xff);
    const QColor borderCol = isDark_ ? QColor(0x32, 0x36, 0x3f) : QColor(0xd5, 0xd8, 0xdf);
    const QColor textCol = isDark_ ? QColor(0xd0, 0xd4, 0xdc) : QColor(0x2a, 0x2d, 0x34);
    p.fillRect(rect(), bg);
    p.setPen(borderCol);
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    QFont f = font();
    f.setPointSize(8);
    p.setFont(f);
    p.setPen(textCol);
    p.drawText(QRect(8, 3, width() - 16, 16), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Waterfall Spectrogram (dBFS)"));

    const QRect plotRect(42, 20, std::max(40, width() - 92), std::max(40, height() - 42));
    if (!img_.isNull()) {
        p.drawImage(plotRect, img_);
    } else {
        p.fillRect(plotRect, QColor(10, 8, 22));
    }
    p.setPen(borderCol);
    p.drawRect(plotRect);

    // Frequency axis ticks
    p.setPen(textCol);
    for (int i = 0; i <= 4; ++i) {
        const double frac = i / 4.0;
        const int x = plotRect.left() + static_cast<int>(frac * plotRect.width());
        const double fHz = frac * nyquistHz_;
        p.drawLine(x, plotRect.bottom(), x, plotRect.bottom() + 3);
        const QString lbl = (fHz >= 1000.0) ? QStringLiteral("%1k").arg(fHz / 1000.0, 0, 'f', 1)
                                            : QStringLiteral("%1").arg(fHz, 0, 'f', 0);
        p.drawText(QRect(x - 20, plotRect.bottom() + 4, 40, 14), Qt::AlignCenter, lbl);
    }

    // Y label
    p.save();
    p.translate(14, plotRect.center().y());
    p.rotate(-90);
    p.drawText(QRect(-45, -8, 90, 16), Qt::AlignCenter, QStringLiteral("Time History"));
    p.restore();

    // Compact dB colorbar
    const QRect barRect(plotRect.right() + 6, plotRect.top(), 10, plotRect.height());
    for (int y = 0; y < barRect.height(); ++y) {
        const double norm = 1.0 - static_cast<double>(y) / std::max(1, barRect.height() - 1);
        p.setPen(QColor(mapThermal(norm)));
        p.drawLine(barRect.left(), barRect.top() + y, barRect.right(), barRect.top() + y);
    }
    p.setPen(borderCol);
    p.drawRect(barRect);
    p.setPen(textCol);
    f.setPointSize(7);
    p.setFont(f);
    p.drawText(QRect(barRect.right() + 2, barRect.top() - 2, 30, 12), Qt::AlignLeft, QStringLiteral("-5"));
    p.drawText(QRect(barRect.right() + 2, barRect.bottom() - 10, 30, 12), Qt::AlignLeft, QStringLiteral("-95"));
}

// ============================================================================
// DfsdmAudioModule
// ============================================================================
DfsdmAudioModule::DfsdmAudioModule(DataBus *dataBus,
                                   TransportManager *transportMgr,
                                   AppSettings *settings,
                                   QWidget *parent)
    : QObject(parent), dataBus_(dataBus), transportMgr_(transportMgr), settings_(settings) {
    // ---- Side Bar: DFSDM Hardware Controls + Mic Array + Noise Cancellation ----
    auto *sbScroll = new QScrollArea(parent);
    sbScroll->setWidgetResizable(true);
    sbScroll->setFrameShape(QFrame::NoFrame);
    auto *sbInner = new QWidget(sbScroll);
    auto *sbLayout = new QVBoxLayout(sbInner);
    sbLayout->setContentsMargins(8, 8, 8, 8);
    sbLayout->setSpacing(6);

    // 1. MEMS / DFSDM Hardware Control
    auto *dfsdmGrp = new QGroupBox(QStringLiteral("MEMS / DFSDM Hardware Control"), sbInner);
    auto *dForm = new QFormLayout(dfsdmGrp);
    dForm->setSpacing(4);

    sessionCombo_ = new QComboBox(dfsdmGrp);
    pdmClockSpin_ = new QSpinBox(dfsdmGrp);
    pdmClockSpin_->setRange(256, 6144);
    pdmClockSpin_->setSuffix(QStringLiteral(" kHz"));
    pdmClockSpin_->setValue(2048);

    sincOrderCombo_ = new QComboBox(dfsdmGrp);
    sincOrderCombo_->addItems({QStringLiteral("FastSinc"), QStringLiteral("Sinc1"), QStringLiteral("Sinc2"),
                               QStringLiteral("Sinc3"), QStringLiteral("Sinc4"), QStringLiteral("Sinc5")});
    sincOrderCombo_->setCurrentIndex(3); // Sinc3

    fosrSpin_ = new QSpinBox(dfsdmGrp);
    fosrSpin_->setRange(1, 1024);
    fosrSpin_->setValue(128);

    iosrSpin_ = new QSpinBox(dfsdmGrp);
    iosrSpin_->setRange(1, 256);
    iosrSpin_->setValue(1);

    rightShiftSpin_ = new QSpinBox(dfsdmGrp);
    rightShiftSpin_->setRange(0, 31);
    rightShiftSpin_->setValue(4);

    gainDbSpin_ = new QDoubleSpinBox(dfsdmGrp);
    gainDbSpin_->setRange(-24.0, 36.0);
    gainDbSpin_->setSuffix(QStringLiteral(" dB"));
    gainDbSpin_->setValue(6.0);

    hpfCheck_ = new QCheckBox(QStringLiteral("Hardware DC-Blocker / HPF"), dfsdmGrp);
    hpfCheck_->setChecked(true);

    dfsdmCalcLabel_ = new QLabel(dfsdmGrp);
    dfsdmCalcLabel_->setWordWrap(true);
    dfsdmCalcLabel_->setStyleSheet(QStringLiteral("font-size: 10px; color: #4ec9b0;"));

    auto *applyDfsdmBtn = new QPushButton(QStringLiteral("Apply DFSDM Config to MCU"), dfsdmGrp);

    dForm->addRow(QStringLiteral("MCU Link:"), sessionCombo_);
    dForm->addRow(QStringLiteral("PDM Clock:"), pdmClockSpin_);
    dForm->addRow(QStringLiteral("Sinc Order:"), sincOrderCombo_);
    dForm->addRow(QStringLiteral("FOSR:"), fosrSpin_);
    dForm->addRow(QStringLiteral("IOSR:"), iosrSpin_);
    dForm->addRow(QStringLiteral("Right Shift:"), rightShiftSpin_);
    dForm->addRow(QStringLiteral("Digital Gain:"), gainDbSpin_);
    dForm->addRow(hpfCheck_);
    dForm->addRow(dfsdmCalcLabel_);
    dForm->addRow(applyDfsdmBtn);
    sbLayout->addWidget(dfsdmGrp);

    // 2. Mic Array & Acoustic Simulator
    auto *arrGrp = new QGroupBox(QStringLiteral("MEMS Array && DoA Source"), sbInner);
    auto *aForm = new QFormLayout(arrGrp);
    aForm->setSpacing(4);

    arrayPresetCombo_ = new QComboBox(arrGrp);
    arrayPresetCombo_->addItems({QStringLiteral("4-Mic Circular Array"),
                                 QStringLiteral("6-Mic Circular Array"),
                                 QStringLiteral("8-Mic Circular Array"),
                                 QStringLiteral("4-Mic Square Array"),
                                 QStringLiteral("2-Mic Linear Array")});

    arrayRadiusSpin_ = new QDoubleSpinBox(arrGrp);
    arrayRadiusSpin_->setRange(10.0, 200.0);
    arrayRadiusSpin_->setSuffix(QStringLiteral(" mm"));
    arrayRadiusSpin_->setValue(45.0);

    simEnableCheck_ = new QCheckBox(QStringLiteral("Live Acoustic Array Simulator"), arrGrp);
    simEnableCheck_->setChecked(true);

    simAngleSlider_ = new QSlider(Qt::Horizontal, arrGrp);
    simAngleSlider_->setRange(0, 358);
    simAngleSlider_->setValue(130);
    simAngleValLabel_ = new QLabel(QStringLiteral("130°"), arrGrp);

    simNoiseSlider_ = new QSlider(Qt::Horizontal, arrGrp);
    simNoiseSlider_->setRange(0, 100);
    simNoiseSlider_->setValue(25);

    auto *angRow = new QHBoxLayout();
    angRow->addWidget(simAngleSlider_, 1);
    angRow->addWidget(simAngleValLabel_);

    aForm->addRow(QStringLiteral("Geometry:"), arrayPresetCombo_);
    aForm->addRow(QStringLiteral("Radius:"), arrayRadiusSpin_);
    aForm->addRow(simEnableCheck_);
    aForm->addRow(QStringLiteral("Sim Angle:"), angRow);
    aForm->addRow(QStringLiteral("Sim Noise:"), simNoiseSlider_);
    sbLayout->addWidget(arrGrp);

    // 3. Noise Cancellation Toolkit
    auto *ncGrp = new QGroupBox(QStringLiteral("Audio Noise Cancellation"), sbInner);
    auto *ncForm = new QFormLayout(ncGrp);
    ncForm->setSpacing(4);

    ncTargetCombo_ = new QComboBox(ncGrp);
    ncTargetCombo_->addItems({QStringLiteral("Host Software DSP (Real-Time)"),
                              QStringLiteral("Remote Embedded Hardware")});

    ncAlgoCombo_ = new QComboBox(ncGrp);
    ncAlgoCombo_->addItems({QStringLiteral("Spectral Subtraction"),
                            QStringLiteral("Wiener Filter"),
                            QStringLiteral("RLS Adaptive (Eigen)"),
                            QStringLiteral("NLMS Adaptive (Ref Mic)"),
                            QStringLiteral("Voice Bandpass (250-3800 Hz)"),
                            QStringLiteral("Bypass (Raw)")});

    ncStrengthSpin_ = new QDoubleSpinBox(ncGrp);
    ncStrengthSpin_->setRange(0.2, 5.0);
    ncStrengthSpin_->setSingleStep(0.2);
    ncStrengthSpin_->setValue(1.8);

    fftWindowCombo_ = new QComboBox(ncGrp);
    fftWindowCombo_->addItems({QStringLiteral("Hann"), QStringLiteral("Blackman-Harris"),
                               QStringLiteral("Hamming"), QStringLiteral("Flat-Top"),
                               QStringLiteral("Rectangular")});

    auto *applyNcBtn = new QPushButton(QStringLiteral("Push NC Config to MCU"), ncGrp);
    applyNcBtn->setProperty("secondary", true);
    auto *exportWavBtn = new QPushButton(QStringLiteral("Export Multi-Ch WAV"), ncGrp);
    exportWavBtn->setProperty("secondary", true);

    ncForm->addRow(QStringLiteral("Execution:"), ncTargetCombo_);
    ncForm->addRow(QStringLiteral("Algorithm:"), ncAlgoCombo_);
    ncForm->addRow(QStringLiteral("Strength:"), ncStrengthSpin_);
    ncForm->addRow(QStringLiteral("FFT Window:"), fftWindowCombo_);
    ncForm->addRow(applyNcBtn);
    ncForm->addRow(exportWavBtn);
    sbLayout->addWidget(ncGrp);
    sbLayout->addStretch();

    sbScroll->setWidget(sbInner);
    sideBar_ = sbScroll;

    // ---- Main Workspace: Left (QChart Spectrum + Waterfall) | Right (Polar DoA + Audio Intensity Heatmap) ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(8, 6, 8, 6);
    mainLayout->setSpacing(5);

    metricsHudLabel_ = new QLabel(QStringLiteral("DFSDM Audio Analyzer Ready"), mainView_);
    metricsHudLabel_->setStyleSheet(QStringLiteral("font-weight: 600; color: #4ec9b0;"));
    mainLayout->addWidget(metricsHudLabel_);

    auto *hSplit = new QSplitter(Qt::Horizontal, mainView_);

    // Left: FFT Magnitude (QChart) + Waterfall Spectrogram
    auto *leftSplit = new QSplitter(Qt::Vertical, hSplit);

    spectrumChart_ = new QChart();
    spectrumChart_->setMargins(QMargins(4, 2, 6, 2));
    spectrumChart_->setBackgroundRoundness(0);
    spectrumChart_->legend()->setVisible(true);
    spectrumChart_->legend()->setAlignment(Qt::AlignTop);
    QFont sf;
    sf.setPointSize(8);
    spectrumChart_->legend()->setFont(sf);

    specAxisX_ = new QValueAxis(spectrumChart_);
    specAxisX_->setTitleText(QStringLiteral("Frequency (Hz)"));
    specAxisX_->setTitleFont(sf);
    specAxisX_->setLabelsFont(sf);
    specAxisX_->setRange(0.0, 8000.0);
    spectrumChart_->addAxis(specAxisX_, Qt::AlignBottom);

    specAxisY_ = new QValueAxis(spectrumChart_);
    specAxisY_->setTitleText(QStringLiteral("Magnitude (dBFS)"));
    specAxisY_->setTitleFont(sf);
    specAxisY_->setLabelsFont(sf);
    specAxisY_->setRange(-100.0, 5.0);
    spectrumChart_->addAxis(specAxisY_, Qt::AlignLeft);

    rawSpecSeries_ = new QLineSeries(spectrumChart_);
    rawSpecSeries_->setName(QStringLiteral("Raw Mic0 (dBFS)"));
    rawSpecSeries_->setPen(QPen(QColor(QStringLiteral("#4fc1ff")), 1.3));
    spectrumChart_->addSeries(rawSpecSeries_);
    rawSpecSeries_->attachAxis(specAxisX_);
    rawSpecSeries_->attachAxis(specAxisY_);

    cleanSpecSeries_ = new QLineSeries(spectrumChart_);
    cleanSpecSeries_->setName(QStringLiteral("Denoised"));
    cleanSpecSeries_->setPen(QPen(QColor(QStringLiteral("#4ec9b0")), 1.9));
    spectrumChart_->addSeries(cleanSpecSeries_);
    cleanSpecSeries_->attachAxis(specAxisX_);
    cleanSpecSeries_->attachAxis(specAxisY_);

    spectrumView_ = new QChartView(spectrumChart_, leftSplit);
    spectrumView_->setRubberBand(QChartView::RectangleRubberBand);
    spectrumView_->setFrameShape(QFrame::StyledPanel);

    waterfallWidget_ = new WaterfallWidget(leftSplit);

    leftSplit->addWidget(spectrumView_);
    leftSplit->addWidget(waterfallWidget_);
    leftSplit->setSizes({320, 260});

    // Right: Polar DoA Source Map (top) + 2D Audio Intensity Heat Map (bottom)
    auto *rightSplit = new QSplitter(Qt::Vertical, hSplit);
    polarWidget_ = new PolarDoaWidget(rightSplit);
    heatmapWidget_ = new AcousticHeatmapWidget(rightSplit);
    rightSplit->addWidget(polarWidget_);
    rightSplit->addWidget(heatmapWidget_);
    rightSplit->setSizes({300, 300});

    hSplit->addWidget(leftSplit);
    hSplit->addWidget(rightSplit);
    hSplit->setSizes({640, 380});
    mainLayout->addWidget(hSplit, 1);

    // Wire controls
    connect(pdmClockSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(sincOrderCombo_, &QComboBox::currentIndexChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(fosrSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(iosrSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(rightShiftSpin_, &QSpinBox::valueChanged, this, &DfsdmAudioModule::updateDfsdmCalculation);
    connect(simAngleSlider_, &QSlider::valueChanged, this, [this](int val) {
        simAngleValLabel_->setText(QStringLiteral("%1°").arg(val));
    });

    connect(applyDfsdmBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onApplyDfsdmToMcu);
    connect(applyNcBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onApplyNoiseToMcu);
    connect(exportWavBtn, &QPushButton::clicked, this, &DfsdmAudioModule::onExportWav);
    connect(transportMgr_, &TransportManager::sessionsChanged, this, &DfsdmAudioModule::refreshSessions);
    if (settings_) {
        connect(settings_, &AppSettings::settingsChanged, this, &DfsdmAudioModule::applySettings);
    }

    applyTheme(true);
    applySettings();
    refreshSessions();
    updateDfsdmCalculation();

    audioTimer_ = new QTimer(this);
    audioTimer_->setInterval(70);
    connect(audioTimer_, &QTimer::timeout, this, &DfsdmAudioModule::onAudioTick);
    audioTimer_->start();
}

QString DfsdmAudioModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1-6 0V6a3 3 0 0 1 3-3z'/>"
        "<path d='M19 10v1a7 7 0 0 1-14 0v-1M12 18v3M8 21h8'/>"
        "</svg>");
}

void DfsdmAudioModule::applyTheme(bool isDark) {
    isDark_ = isDark;
    const QColor bg = isDark ? QColor(QStringLiteral("#1e2024")) : QColor(QStringLiteral("#ffffff"));
    const QColor fg = isDark ? QColor(QStringLiteral("#d0d4dc")) : QColor(QStringLiteral("#2a2d34"));
    const QColor grid = isDark ? QColor(QStringLiteral("#32363f")) : QColor(QStringLiteral("#e2e5ea"));

    spectrumChart_->setBackgroundBrush(QBrush(bg));
    spectrumChart_->setPlotAreaBackgroundVisible(true);
    spectrumChart_->setPlotAreaBackgroundBrush(QBrush(bg));
    spectrumChart_->legend()->setLabelColor(fg);
    for (QValueAxis *ax : {specAxisX_, specAxisY_}) {
        ax->setLinePenColor(grid);
        ax->setGridLineColor(grid);
        ax->setLabelsColor(fg);
        ax->setTitleBrush(QBrush(fg));
    }
    waterfallWidget_->setDarkTheme(isDark);
    polarWidget_->setDarkTheme(isDark);
    heatmapWidget_->setDarkTheme(isDark);
}

void DfsdmAudioModule::applySettings() {
    const bool aa = settings_ ? settings_->chartAntialiasing() : true;
    const bool gl = settings_ ? settings_->chartOpenGl() : false;
    spectrumView_->setRenderHint(QPainter::Antialiasing, aa);
    rawSpecSeries_->setUseOpenGL(gl);
    cleanSpecSeries_->setUseOpenGL(gl);
    polarWidget_->setAntialiasing(aa);
    heatmapWidget_->setAntialiasing(aa);
}

void DfsdmAudioModule::refreshSessions() {
    sessionCombo_->clear();
    for (const auto &s : transportMgr_->sessions()) {
        sessionCombo_->addItem(s.displayName, s.id);
    }
}

void DfsdmAudioModule::updateDfsdmCalculation() {
    const auto info = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    dfsdmCalcLabel_->setText(QString::fromStdString(info.summary));
    dfsdmCalcLabel_->setStyleSheet(info.overflowRisk
                                       ? QStringLiteral("font-size: 10px; color: #f44747; font-weight: 600;")
                                       : QStringLiteral("font-size: 10px; color: #4ec9b0;"));
}

void DfsdmAudioModule::onApplyDfsdmToMcu() {
    const QString sid = sessionCombo_->currentData().toString();
    if (sid.isEmpty()) return;
    DfsdmHardwareConfig cfg;
    cfg.pdmClockKhz = pdmClockSpin_->value();
    cfg.sincOrder = sincOrderCombo_->currentIndex();
    cfg.fosr = fosrSpin_->value();
    cfg.iosr = iosrSpin_->value();
    cfg.rightBitShift = rightShiftSpin_->value();
    cfg.digitalGainDb = gainDbSpin_->value();
    cfg.hpfEnabled = hpfCheck_->isChecked();
    cfg.beamSteerDeg = simAngleSlider_->value();
    transportMgr_->sendToTransport(sid, EmbeddedControlProtocol::makeDfsdmConfigJson(cfg));
}

void DfsdmAudioModule::onApplyNoiseToMcu() {
    const QString sid = sessionCombo_->currentData().toString();
    if (sid.isEmpty()) return;
    NoiseCancelConfig cfg;
    cfg.runOnHardware = (ncTargetCombo_->currentIndex() == 1);
    static const char *algos[] = {"spectral_sub", "wiener", "rls", "nlms", "bandpass", "bypass"};
    cfg.algorithm = QString::fromLatin1(algos[qBound(0, ncAlgoCombo_->currentIndex(), 5)]);
    cfg.suppressionDb = ncStrengthSpin_->value() * 10.0;
    transportMgr_->sendToTransport(sid, EmbeddedControlProtocol::makeNoiseCancelJson(cfg));
}

void DfsdmAudioModule::onAudioTick() {
    if (!simEnableCheck_->isChecked() || !mainView_->isVisible()) return;

    const auto dfsdmInfo = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    const double fs = std::clamp(dfsdmInfo.outputSampleRateHz, 8000.0, 48000.0);

    static const dsp::ArrayPreset presets[] = {
        dsp::ArrayPreset::Circular4, dsp::ArrayPreset::Circular6, dsp::ArrayPreset::Circular8,
        dsp::ArrayPreset::Square4, dsp::ArrayPreset::Linear2
    };
    const auto mics = dsp::DoaEstimator::presetGeometry(
        presets[qBound(0, arrayPresetCombo_->currentIndex(), 4)], arrayRadiusSpin_->value());

    const double noiseStd = simNoiseSlider_->value() * 0.008;
    const double targetAngle = static_cast<double>(simAngleSlider_->value());
    constexpr std::size_t frameN = 512;

    auto channels = dsp::DoaEstimator::simulateMicArrayFrame(mics, fs, frameN, targetAngle, noiseStd, simTimeSec_);
    simTimeSec_ += static_cast<double>(frameN) / fs;
    lastRecordedChannels_ = channels;

    // Run DoA localization (SRP-PHAT)
    const auto doa = dsp::DoaEstimator::estimateSrpPhat(channels, mics, fs);
    polarWidget_->setDoaData(doa, mics, targetAngle);

    // Publish live DoA azimuth onto DataBus
    const double ts = dataBus_->elapsedSeconds();
    dataBus_->publishSample(QStringLiteral("dfsdm://doa/azimuth_deg"), ts, doa.estimatedAzimuthDeg);

    // Noise cancellation
    static const dsp::NoiseAlgo algoMap[] = {
        dsp::NoiseAlgo::SpectralSubtraction, dsp::NoiseAlgo::WienerFilter,
        dsp::NoiseAlgo::RlsAdaptive, dsp::NoiseAlgo::NlmsAdaptive,
        dsp::NoiseAlgo::VoiceBandpass, dsp::NoiseAlgo::Bypass
    };
    const auto algo = algoMap[qBound(0, ncAlgoCombo_->currentIndex(), 5)];
    const auto ncOut = dsp::NoiseCanceller::process(
        channels[0], channels.size() > 1 ? channels[1] : channels[0],
        fs, algo, 32, 0.08, ncStrengthSpin_->value());

    // FFT Spectrum (Raw vs Denoised)
    static const dsp::FftWindow winMap[] = {
        dsp::FftWindow::Hann, dsp::FftWindow::BlackmanHarris, dsp::FftWindow::Hamming,
        dsp::FftWindow::FlatTop, dsp::FftWindow::Rectangular
    };
    const auto winType = winMap[qBound(0, fftWindowCombo_->currentIndex(), 4)];
    const auto rawSpec = dsp::FftEngine::computeSpectrum(channels[0], fs, winType);
    const auto cleanSpec = dsp::FftEngine::computeSpectrum(ncOut.cleaned, fs, winType);

    // Update 2D Audio Intensity Heat Map under Polar DoA Radar
    heatmapWidget_->updateField(doa, mics, cleanSpec.peakMagDb);

    // Update Qt Charts FFT Spectrum
    const std::size_t nBins = std::min(rawSpec.freqHz.size(), cleanSpec.magDb.size());
    QList<QPointF> rawPts, cleanPts;
    rawPts.reserve(static_cast<qsizetype>(nBins));
    cleanPts.reserve(static_cast<qsizetype>(nBins));
    for (std::size_t i = 0; i < nBins; ++i) {
        rawPts.append(QPointF(rawSpec.freqHz[i], rawSpec.magDb[i]));
        cleanPts.append(QPointF(cleanSpec.freqHz[i], cleanSpec.magDb[i]));
    }
    cleanSpecSeries_->setName(QStringLiteral("Denoised (%1)").arg(ncAlgoCombo_->currentText().split(' ').first()));
    rawSpecSeries_->replace(rawPts);
    cleanSpecSeries_->replace(cleanPts);
    specAxisX_->setRange(0.0, 0.5 * fs);
    specAxisY_->setRange(-100.0, 5.0);

    // Update Waterfall Spectrogram
    waterfallWidget_->pushSpectrumRow(cleanSpec.magDb, 0.5 * fs);

    metricsHudLabel_->setText(
        QStringLiteral("Fs: %1 Hz   |   Peak: %2 Hz (%3 dBFS)   |   DoA: %4° (Target: %5°)   |   SNR Gain: %6 dB")
            .arg(fs, 0, 'f', 0)
            .arg(cleanSpec.peakFreqHz, 0, 'f', 0)
            .arg(cleanSpec.peakMagDb, 0, 'f', 1)
            .arg(doa.estimatedAzimuthDeg, 0, 'f', 1)
            .arg(targetAngle, 0, 'f', 0)
            .arg(ncOut.snrImprovementDb, 0, 'f', 1));
}

void DfsdmAudioModule::onExportWav() {
    if (lastRecordedChannels_.empty()) return;
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Export Multi-Channel DFSDM Audio"),
        QStringLiteral("dfsdm_capture.wav"), QStringLiteral("WAV Audio (*.wav)"));
    if (path.isEmpty()) return;
    const auto info = dsp::DfsdmCalculator::analyze(
        pdmClockSpin_->value(), sincOrderCombo_->currentIndex(),
        fosrSpin_->value(), iosrSpin_->value(), rightShiftSpin_->value());
    dsp::writeWav16(path.toStdString(), lastRecordedChannels_,
                    static_cast<int>(std::clamp(info.outputSampleRateHz, 8000.0, 48000.0)));
}

} // namespace emb
