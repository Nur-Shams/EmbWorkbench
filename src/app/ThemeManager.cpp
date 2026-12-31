#include "app/ThemeManager.h"

#include <QApplication>
#include <QFile>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>

namespace emb {

ThemeManager::ThemeManager(QApplication *app, QObject *parent)
    : QObject(parent), app_(app) {
    app_->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QSettings settings;
    const bool savedDark = settings.value(QStringLiteral("ui/darkTheme"), true).toBool();
    setDark(savedDark);
}

void ThemeManager::setDark(bool dark) {
    isDark_ = dark;

    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor(0x1e, 0x1e, 0x1e));
        pal.setColor(QPalette::WindowText, QColor(0xd4, 0xd4, 0xd4));
        pal.setColor(QPalette::Base, QColor(0x25, 0x25, 0x26));
        pal.setColor(QPalette::AlternateBase, QColor(0x2d, 0x2d, 0x30));
        pal.setColor(QPalette::Text, QColor(0xd4, 0xd4, 0xd4));
        pal.setColor(QPalette::Button, QColor(0x3a, 0x3d, 0x41));
        pal.setColor(QPalette::ButtonText, QColor(0xff, 0xff, 0xff));
        pal.setColor(QPalette::Highlight, QColor(0x09, 0x47, 0x71));
        pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        pal.setColor(QPalette::PlaceholderText, QColor(0x85, 0x85, 0x85));
    } else {
        pal.setColor(QPalette::Window, QColor(0xff, 0xff, 0xff));
        pal.setColor(QPalette::WindowText, QColor(0x33, 0x33, 0x33));
        pal.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
        pal.setColor(QPalette::AlternateBase, QColor(0xf3, 0xf3, 0xf3));
        pal.setColor(QPalette::Text, QColor(0x33, 0x33, 0x33));
        pal.setColor(QPalette::Button, QColor(0xe4, 0xe6, 0xf1));
        pal.setColor(QPalette::ButtonText, QColor(0x33, 0x33, 0x33));
        pal.setColor(QPalette::Highlight, QColor(0x00, 0x60, 0xc0));
        pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        pal.setColor(QPalette::PlaceholderText, QColor(0x76, 0x76, 0x76));
    }
    app_->setPalette(pal);

    QFile qss(dark ? QStringLiteral(":/themes/dark.qss") : QStringLiteral(":/themes/light.qss"));
    if (qss.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app_->setStyleSheet(QString::fromUtf8(qss.readAll()));
    }

    QSettings settings;
    settings.setValue(QStringLiteral("ui/darkTheme"), dark);
    emit themeChanged(dark);
}

void ThemeManager::toggle() {
    setDark(!isDark_);
}

} // namespace emb
