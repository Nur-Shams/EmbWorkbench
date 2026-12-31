#pragma once

#include <QList>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

namespace emb {

/**
 * Qt Creator-style vertical Mode Selector bar:
 * 76px wide charcoal strip with crisp 26px SVG icons ABOVE compact labels,
 * bottom Output Pane toggle, and Settings gear button.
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
    void openSettingsRequested();

private:
    static QIcon renderSvgIcon(const QString &svgMarkup, const QColor &color);

    QVBoxLayout *topLayout_ = nullptr;
    QList<QToolButton *> buttons_;
    QList<QString> svgSources_;
    int currentIndex_ = -1;
};

} // namespace emb
