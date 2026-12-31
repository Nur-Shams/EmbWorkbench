#include "app/ActivityBar.h"

#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace emb {

ActivityBar::ActivityBar(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ActivityBar"));
    setFixedWidth(50);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 6, 0, 8);
    root->setSpacing(2);

    topLayout_ = new QVBoxLayout();
    topLayout_->setContentsMargins(0, 0, 0, 0);
    topLayout_->setSpacing(2);
    root->addLayout(topLayout_);
    root->addStretch();

    // Bottom utility actions: Toggle Terminal & Toggle Theme
    const QString termSvg = QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<rect x='3' y='4' width='18' height='16' rx='2'/>"
        "<path d='M7 9l3 3-3 3M13 15h4'/>"
        "</svg>");
    auto *termBtn = new QToolButton(this);
    termBtn->setFixedSize(50, 44);
    termBtn->setIcon(renderSvgIcon(termSvg, QColor(0x9e, 0x9e, 0x9e)));
    termBtn->setIconSize(QSize(22, 22));
    termBtn->setToolTip(QStringLiteral("Toggle Bottom Terminal Panel (Ctrl+J)"));
    termBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; }"
        "QToolButton:hover { background: rgba(255,255,255,0.08); }"));
    connect(termBtn, &QToolButton::clicked, this, &ActivityBar::toggleTerminalRequested);
    root->addWidget(termBtn);

    const QString themeSvg = QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<circle cx='12' cy='12' r='4'/>"
        "<path d='M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41'/>"
        "</svg>");
    auto *themeBtn = new QToolButton(this);
    themeBtn->setFixedSize(50, 44);
    themeBtn->setIcon(renderSvgIcon(themeSvg, QColor(0x9e, 0x9e, 0x9e)));
    themeBtn->setIconSize(QSize(22, 22));
    themeBtn->setToolTip(QStringLiteral("Toggle Dark / Light Theme"));
    themeBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; }"
        "QToolButton:hover { background: rgba(255,255,255,0.08); }"));
    connect(themeBtn, &QToolButton::clicked, this, &ActivityBar::toggleThemeRequested);
    root->addWidget(themeBtn);
}

QIcon ActivityBar::renderSvgIcon(const QString &svgMarkup, const QColor &color) {
    QString colored = svgMarkup;
    colored.replace(QStringLiteral("currentColor"), color.name());
    QSvgRenderer renderer(colored.toUtf8());
    QPixmap pm(48, 48);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(4, 4, 40, 40));
    return QIcon(pm);
}

int ActivityBar::addActivity(const QString &id, const QString &tooltip, const QString &svgMarkup) {
    const int idx = buttons_.size();
    auto *btn = new QToolButton(this);
    btn->setObjectName(QStringLiteral("activity_%1").arg(id));
    btn->setFixedSize(50, 48);
    btn->setIconSize(QSize(24, 24));
    btn->setToolTip(tooltip);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setIcon(renderSvgIcon(svgMarkup, QColor(0x85, 0x85, 0x85)));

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
        buttons_[i]->setIcon(renderSvgIcon(svgSources_[i], active ? QColor(0xff, 0xff, 0xff) : QColor(0x85, 0x85, 0x85)));
        buttons_[i]->setStyleSheet(active
            ? QStringLiteral(
                "QToolButton { background: rgba(255,255,255,0.06); border: none; border-left: 3px solid #007acc; }")
            : QStringLiteral(
                "QToolButton { background: transparent; border: none; border-left: 3px solid transparent; }"
                "QToolButton:hover { background: rgba(255,255,255,0.06); }"));
    }

    emit activitySelected(currentIndex_);
}

int ActivityBar::activeIndex() const {
    return currentIndex_;
}

} // namespace emb
