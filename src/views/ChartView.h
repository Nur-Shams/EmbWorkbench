#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

class QCustomPlot;
class QCPGraph;
class QCPCurve;
class QCPItemStraightLine;

namespace emb {

class ChartModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit ChartModule(DataBus *dataBus, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("charts"); }
    QString title() const override { return QStringLiteral("Universal Charts"); }
    QString tooltip() const override { return QStringLiteral("Real-Time Multi-Interface Oscilloscope & Chart View"); }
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
    void onAddMathChannel();

private:
    struct MathChannelDef {
        QString outUri;
        QString chA;
        QString chB;
        int opIndex = 0; // 0: A-B, 1: A+B, 2: A*B, 3: |A|
    };

    QColor colorForIndex(int index) const;
    void setupPlotStyling(bool isDark);
    void updateChannelCombos();
    void evaluateMathChannels();
    void updateCursorsReadout();

    DataBus *dataBus_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    QListWidget *channelList_ = nullptr;
    QComboBox *modeCombo_ = nullptr;
    QComboBox *windowCombo_ = nullptr;
    QCheckBox *autoScaleYCheck_ = nullptr;
    QPushButton *pauseBtn_ = nullptr;

    // Oscilloscope trigger controls
    QComboBox *triggerChanCombo_ = nullptr;
    QComboBox *triggerEdgeCombo_ = nullptr;
    QDoubleSpinBox *triggerLevelSpin_ = nullptr;

    // Math channel builder
    QComboBox *mathACombo_ = nullptr;
    QComboBox *mathOpCombo_ = nullptr;
    QComboBox *mathBCombo_ = nullptr;
    QList<MathChannelDef> mathChannels_;

    // Cursors
    QCheckBox *cursorsCheck_ = nullptr;
    QLabel *cursorReadout_ = nullptr;
    QLabel *deltaReadout_ = nullptr;
    QCPItemStraightLine *cursorLineA_ = nullptr;
    QCPItemStraightLine *cursorLineB_ = nullptr;
    double cursorAX_ = 0.0;
    double cursorBX_ = 0.0;
    bool nextClickSetsB_ = false;

    QCustomPlot *plot_ = nullptr;
    QCPCurve *xyCurve_ = nullptr;
    QTimer *renderTimer_ = nullptr;
    QHash<QString, QCPGraph *> graphs_;
    QHash<QString, QListWidgetItem *> channelItems_;
    bool isDarkTheme_ = true;
    int colorCounter_ = 0;
    int sidebarUpdateDivider_ = 0;
};

} // namespace emb
