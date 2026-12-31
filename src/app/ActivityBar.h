#pragma once

#include <QList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace emb {

/**
 * Qt Creator-style vertical Mode Selector bar:
 * 74px wide charcoal strip with crisp SVG icons ABOVE compact mode labels,
 * subtle horizontal dividers, and Qt Creator active highlight styling.
 */
class ActivityBar : public QWidget {
    Q_OBJECT

public:
    explicit ActivityBar(QWidget *parent = nullptr);

    int addActivity(const QString &id,
                    const QString &shortLabel,
                    const QString &tooltip,
                    const QString &svgMarkup);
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
