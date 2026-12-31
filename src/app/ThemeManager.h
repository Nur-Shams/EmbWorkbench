#pragma once

#include <QObject>

class QApplication;

namespace emb {

class ThemeManager : public QObject {
    Q_OBJECT

public:
    explicit ThemeManager(QApplication *app, QObject *parent = nullptr);

    bool isDark() const { return isDark_; }
    void setDark(bool dark);
    void toggle();

signals:
    void themeChanged(bool isDark);

private:
    QApplication *app_;
    bool isDark_ = true;
};

} // namespace emb
