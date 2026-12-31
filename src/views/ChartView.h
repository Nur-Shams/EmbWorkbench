#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

class QCustomPlot;
class QCPGraph;

namespace emb {

class ChartModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit ChartModule(DataBus *dataBus, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("charts"); }
    QString title() const override { return QStringLiteral("Universal Charts"); }
    QString tooltip() const override { return QStringLiteral("Real-Time Multi-Interface Chart View"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);

private slots:
    void onChannelAdded(const QString &uri);
    void onChannelsCleared();
    void onRenderTick();
    void onClearPlot();
    void onExportPng();
    void onExportCsv();

private:
    QColor colorForIndex(int index) const;
    void setupPlotStyling(bool isDark);

    DataBus *dataBus_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    QListWidget *channelList_ = nullptr;
    QComboBox *windowCombo_ = nullptr;
    QCheckBox *autoScaleYCheck_ = nullptr;
    QPushButton *pauseBtn_ = nullptr;
    QLabel *cursorReadout_ = nullptr;

    QCustomPlot *plot_ = nullptr;
    QTimer *renderTimer_ = nullptr;
    QHash<QString, QCPGraph *> graphs_;
    QHash<QString, QListWidgetItem *> channelItems_;
    bool isDarkTheme_ = true;
    int colorCounter_ = 0;
};

} // namespace emb
