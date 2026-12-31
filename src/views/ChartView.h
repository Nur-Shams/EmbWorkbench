#pragma once

#include "core/AppSettings.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "widgets/SmartChartWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHash>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QTimer>
#include <QWidget>
#include <array>

namespace emb {

class ChartModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit ChartModule(DataBus *dataBus, AppSettings *settings, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("charts"); }
    QString title() const override { return QStringLiteral("Universal Charts"); }
    QString tooltip() const override { return QStringLiteral("Multi-Chart QChart Oscilloscope & Static Data Viewer"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

public slots:
    void applyTheme(bool isDark);
    void applySettings();

private slots:
    void onChannelAdded(const QString &uri);
    void onChannelsCleared();
    void onLayoutModeChanged(int index);
    void onRenderTick();
    void onClearPlot();
    void onLoadStaticFile();
    void onExportPng();
    void onExportCsv();
    void onAddMathChannel();

private:
    struct MathChannelDef {
        QString outUri;
        QString chA;
        QString chB;
        int opIndex = 0;
    };

    void updateChannelCombos();
    void evaluateMathChannels();
    void rebuildChartGrid(int layoutIndex);

    DataBus *dataBus_;
    AppSettings *settings_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;
    QGridLayout *chartsGrid_ = nullptr;

    QComboBox *chartArrayCombo_ = nullptr;
    QListWidget *channelList_ = nullptr;
    QComboBox *modeCombo_ = nullptr;
    QComboBox *windowCombo_ = nullptr;
    QCheckBox *autoScaleYCheck_ = nullptr;
    QPushButton *pauseBtn_ = nullptr;

    QComboBox *triggerChanCombo_ = nullptr;
    QComboBox *triggerEdgeCombo_ = nullptr;
    QDoubleSpinBox *triggerLevelSpin_ = nullptr;

    QComboBox *mathACombo_ = nullptr;
    QComboBox *mathOpCombo_ = nullptr;
    QComboBox *mathBCombo_ = nullptr;
    QList<MathChannelDef> mathChannels_;

    std::array<SmartChartWidget *, 4> charts_{};
    int activeChartCount_ = 1;
    QHash<QString, QListWidgetItem *> channelItems_;
    QTimer *renderTimer_ = nullptr;
    bool isDarkTheme_ = true;
    int sidebarUpdateDivider_ = 0;
};

} // namespace emb
