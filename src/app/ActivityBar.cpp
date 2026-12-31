#include "app/ActivityBar.h"

#include <QFrame>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace emb {

ActivityBar::ActivityBar(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ActivityBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(64);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 4, 0, 6);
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
    termBtn->setFixedSize(62, 42);
    termBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    termBtn->setText(QStringLiteral("Output"));
    termBtn->setIcon(renderSvgIcon(termSvg, QColor(0xa6, 0xac, 0xb8)));
    termBtn->setIconSize(QSize(16, 16));
    termBtn->setToolTip(QStringLiteral("Toggle Bottom Output / Terminal Pane (Ctrl+J)"));
    termBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #9ea4b0; border: none; font-size: 9px; padding: 3px 2px; }"
        "QToolButton:hover { background: #262a33; color: #ffffff; }"));
    connect(termBtn, &QToolButton::clicked, this, &ActivityBar::toggleTerminalRequested);
    root->addWidget(termBtn);

    const QString themeSvg = QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<circle cx='12' cy='12' r='4'/>"
        "<path d='M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41'/>"
        "</svg>");
    auto *themeBtn = new QToolButton(this);
    themeBtn->setFixedSize(62, 42);
    themeBtn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    themeBtn->setText(QStringLiteral("Theme"));
    themeBtn->setIcon(renderSvgIcon(themeSvg, QColor(0xa6, 0xac, 0xb8)));
    themeBtn->setIconSize(QSize(16, 16));
    themeBtn->setToolTip(QStringLiteral("Toggle Flat Dark / Light Theme"));
    themeBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: #9ea4b0; border: none; font-size: 9px; padding: 3px 2px; }"
        "QToolButton:hover { background: #262a33; color: #ffffff; }"));
    connect(themeBtn, &QToolButton::clicked, this, &ActivityBar::toggleThemeRequested);
    root->addWidget(themeBtn);
}

QIcon ActivityBar::renderSvgIcon(const QString &svgMarkup, const QColor &color) {
    QString colored = svgMarkup;
    colored.replace(QStringLiteral("currentColor"), color.name());
    QSvgRenderer renderer(colored.toUtf8());
    QPixmap pm(48, 48);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(2, 2, 20, 20));
    return QIcon(pm);
}

int ActivityBar::addActivity(const QString &id,
                             const QString &shortLabel,
                             const QString &tooltip,
                             const QString &svgMarkup) {
    const int idx = buttons_.size();
    auto *btn = new QToolButton(this);
    btn->setObjectName(QStringLiteral("mode_%1").arg(id));
    btn->setFixedSize(62, 48);
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setText(shortLabel);
    btn->setIconSize(QSize(20, 20));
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
                "border-left: 3px solid #41cd52; font-size: 9px; font-weight: 600; padding: 4px 2px; }")
            : QStringLiteral(
                "QToolButton { background: transparent; color: #9ea4b0; border: none; "
                "border-left: 3px solid transparent; font-size: 9px; padding: 4px 2px; }"
                "QToolButton:hover { background: #1e2129; color: #eceef2; }"));
    }

    emit activitySelected(currentIndex_);
}

int ActivityBar::activeIndex() const {
    return currentIndex_;
}

} // namespace emb
