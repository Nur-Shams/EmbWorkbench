#include "app/ActivityBar.h"

#include <QFrame>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace emb {

ActivityBar::ActivityBar(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ActivityBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(76);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 4, 2, 6); // 2px right margin leaves crisp border visible
    root->setSpacing(0);

    topLayout_ = new QVBoxLayout();
    topLayout_->setContentsMargins(0, 0, 0, 0);
    topLayout_->setSpacing(2);
    root->addLayout(topLayout_);
    root->addStretch();

    auto *sep = new QFrame(this);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QStringLiteral("background-color: #2d313a; max-height: 1px; margin: 4px 8px;"));
    root->addWidget(sep);

    const QString termSvg = QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<rect x='3' y='4' width='18' height='16' rx='2'/>"
        "<path d='M7 9l3 3-3 3M13 15h4'/>"
        "</svg>");
    auto *termBtn = new QToolButton(this);
    termBtn->setFixedSize(74, 46);
    termBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    termBtn->setText(QStringLiteral("Output"));
    termBtn->setIcon(renderSvgIcon(termSvg, QColor(0xa6, 0xac, 0xb8)));
    termBtn->setIconSize(QSize(20, 20));
    termBtn->setCursor(Qt::PointingHandCursor);
    termBtn->setToolTip(QStringLiteral("Toggle Bottom Output / Terminal Pane (Ctrl+J)"));
    termBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #9ea4b0; border: none; font-size: 9.5px; padding: 3px 2px; }"
        "QToolButton:hover { background: #262a33; color: #ffffff; }"));
    connect(termBtn, &QToolButton::clicked, this, &ActivityBar::toggleTerminalRequested);
    root->addWidget(termBtn);

    const QString gearSvg = QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<circle cx='12' cy='12' r='3'/>"
        "<path d='M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 "
        "1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83"
        "l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 "
        "1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33h.01a1.65 1.65 0 0 0 1-1.51V3"
        "a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06"
        "a1.65 1.65 0 0 0-.33 1.82v.01a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z'/>"
        "</svg>");
    auto *settingsBtn = new QToolButton(this);
    settingsBtn->setFixedSize(74, 46);
    settingsBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    settingsBtn->setText(QStringLiteral("Settings"));
    settingsBtn->setIcon(renderSvgIcon(gearSvg, QColor(0xa6, 0xac, 0xb8)));
    settingsBtn->setIconSize(QSize(20, 20));
    settingsBtn->setCursor(Qt::PointingHandCursor);
    settingsBtn->setToolTip(QStringLiteral("Open Settings (Theme, Chart Anti-Aliasing, OpenGL, Grid)"));
    settingsBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #9ea4b0; border: none; font-size: 9.5px; padding: 3px 2px; }"
        "QToolButton:hover { background: #262a33; color: #ffffff; }"));
    connect(settingsBtn, &QToolButton::clicked, this, &ActivityBar::openSettingsRequested);
    root->addWidget(settingsBtn);
}

QIcon ActivityBar::renderSvgIcon(const QString &svgMarkup, const QColor &color) {
    QString colored = svgMarkup;
    colored.replace(QStringLiteral("currentColor"), color.name());
    QSvgRenderer renderer(colored.toUtf8());
    QPixmap pm(56, 56);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(2, 2, 24, 24));
    return QIcon(pm);
}

int ActivityBar::addActivity(const QString &id,
                             const QString &shortLabel,
                             const QString &tooltip,
                             const QString &svgMarkup) {
    const int idx = buttons_.size();
    auto *btn = new QToolButton(this);
    btn->setObjectName(QStringLiteral("mode_%1").arg(id));
    btn->setFixedSize(74, 56);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setText(shortLabel);
    btn->setIconSize(QSize(25, 25)); // +25% bigger icons
    btn->setToolTip(tooltip);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setIcon(renderSvgIcon(svgMarkup, QColor(0x9e, 0xa4, 0xb0)));

    connect(btn, &QToolButton::clicked, this, [this, idx]() {
        if (currentIndex_ == idx) {
            emit activeActivityReclicked(idx);
        } else {
            setActiveIndex(idx);
        }
    });

    buttons_.push_back(btn);
    svgSources_.push_back(svgMarkup);
    topLayout_->addWidget(btn);
    return idx;
}

void ActivityBar::setActiveIndex(int index) {
    if (index < 0 || index >= buttons_.size()) return;
    currentIndex_ = index;

    for (int i = 0; i < buttons_.size(); ++i) {
        const bool active = (i == currentIndex_);
        buttons_[i]->setIcon(renderSvgIcon(
            svgSources_[i],
            active ? QColor(0x41, 0xcd, 0x52) : QColor(0x9e, 0xa4, 0xb0)));
        buttons_[i]->setStyleSheet(active
            ? QStringLiteral(
                "QToolButton { background: #262a33; color: #ffffff; border: none; "
                "border-left: 3px solid #41cd52; font-size: 9.5px; font-weight: 600; padding: 4px 2px; }")
            : QStringLiteral(
                "QToolButton { background: transparent; color: #9ea4b0; border: none; "
                "border-left: 3px solid transparent; font-size: 9.5px; padding: 4px 2px; }"
                "QToolButton:hover { background: #1e2129; color: #eceef2; }"));
    }

    emit activitySelected(currentIndex_);
}

int ActivityBar::activeIndex() const {
    return currentIndex_;
}

} // namespace emb
