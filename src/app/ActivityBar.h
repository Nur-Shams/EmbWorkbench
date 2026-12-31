#pragma once

#include <QButtonGroup>
#include <QList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace emb {

/**
 * VS Code-style vertical Activity Bar with crisp SVG icons and an active left indicator strip.
 */
class ActivityBar : public QWidget {
    Q_OBJECT

public:
    explicit ActivityBar(QWidget *parent = nullptr);

    int addActivity(const QString &id, const QString &tooltip, const QString &svgMarkup);
    void setActiveIndex(int index);
    int activeIndex() const;

signals:
    void activitySelected(int index);
    void activeActivityReclicked(int index);
    void toggleTerminalRequested();
    void toggleThemeRequested();

private:
    static QIcon renderSvgIcon(const QString &svgMarkup, const QColor &color);

    QVBoxLayout *topLayout_ = nullptr;
    QList<QToolButton *> buttons_;
    QList<QString> svgSources_;
    int currentIndex_ = -1;
};

} // namespace emb
