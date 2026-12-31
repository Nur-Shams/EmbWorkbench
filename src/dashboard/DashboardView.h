#pragma once

#include "core/AppSettings.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "transports/TransportManager.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHash>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

namespace emb {

struct DashboardItemSpec {
    QString id;
    QString kind; // Gauge, Led, Lcd, Slider, Button, MiniPlot
    QString title;
    QString sourceChannel;       // DataBus URI read by visualizers
    QString destinationChannel;  // DataBus URI published by controls / forwarded
    QString targetSessionId;     // Optional Transport session ID for TX commands
    QString units;
    double minVal = -2.0;
    double maxVal = 2.0;
    double threshold = 0.5;
    QString txCommandTemplate;   // e.g. "SET_GAIN={{value}}\n"
    int x = 20;
    int y = 20;
    int w = 220;
    int h = 180;
};

class DashboardTileWidget;
class DesignerCanvasWidget;

/**
 * Independent top-level runtime window that executes a dashboard in a dedicated
 * worker QThread (sampling DataBus off the UI thread) so it can run cleanly alongside
 * the IDE — and can also be launched directly via `--run-dashboard <file.dashboard.json>`.
 */
class DashboardRuntimeWindow : public QWidget {
    Q_OBJECT

public:
    explicit DashboardRuntimeWindow(const QJsonObject &dashboardJson,
                                    DataBus *dataBus,
                                    TransportManager *transportMgr,
                                    AppSettings *settings = nullptr,
                                    QWidget *parent = nullptr);
    ~DashboardRuntimeWindow() override;

    static DashboardRuntimeWindow *launchFromFile(const QString &jsonPath,
                                                  DataBus *dataBus,
                                                  TransportManager *transportMgr,
                                                  AppSettings *settings = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void stopWorker();

    DataBus *dataBus_;
    TransportManager *transportMgr_;
    AppSettings *settings_ = nullptr;
    QWidget *runtimeCanvas_ = nullptr;
    QLabel *threadStatusLabel_ = nullptr;
    QList<DashboardTileWidget *> runtimeTiles_;
    QThread *workerThread_ = nullptr;
    QObject *workerObj_ = nullptr;
};

/**
 * Qt UI Designer-style Custom Front-Panel Dashboard Builder with grid/snapping,
 * resizable widgets, Source/Destination bindings, and independent threaded Run window.
 */
class DashboardModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit DashboardModule(DataBus *dataBus,
                             TransportManager *transportMgr,
                             AppSettings *settings = nullptr,
                             QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("dashboard"); }
    QString title() const override { return QStringLiteral("Custom Dashboard"); }
    QString tooltip() const override { return QStringLiteral("Qt Designer-Style Custom Dashboard Builder & Independent Threaded Runtime"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

    QJsonObject toJson() const;
    void fromJson(const QJsonObject &obj);

public slots:
    void applySettings();
    void refreshChannelsAndSessions();
    void launchRuntimeWindow();

private slots:
    void onAddWidgetFromPalette(QListWidgetItem *item);
    void onTileSelected(const QString &tileId);
    void onTileGeometryChanged(const QString &tileId, int x, int y, int w, int h);
    void onApplyTileProps();
    void onDeleteSelectedTile();
    void onEditModeToggled(bool editMode);
    void onRefreshTick();
    void onLoadDemoPanel();
    void onSaveDashboard();
    void onLoadDashboard();

private:
    void addTile(const DashboardItemSpec &spec);
    void clearTiles();

    DataBus *dataBus_;
    TransportManager *transportMgr_;
    AppSettings *settings_ = nullptr;

    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;
    DesignerCanvasWidget *canvas_ = nullptr;

    QListWidget *widgetPalette_ = nullptr;
    QLineEdit *propTitleEdit_ = nullptr;
    QComboBox *propSourceCombo_ = nullptr;
    QComboBox *propDestCombo_ = nullptr;
    QComboBox *propSessionCombo_ = nullptr;
    QLineEdit *propUnitsEdit_ = nullptr;
    QDoubleSpinBox *propMinSpin_ = nullptr;
    QDoubleSpinBox *propMaxSpin_ = nullptr;
    QDoubleSpinBox *propThreshSpin_ = nullptr;
    QLineEdit *propCmdEdit_ = nullptr;
    QSpinBox *propXSpin_ = nullptr;
    QSpinBox *propYSpin_ = nullptr;
    QSpinBox *propWSpin_ = nullptr;
    QSpinBox *propHSpin_ = nullptr;

    QToolButton *runWinBtn_ = nullptr;
    QToolButton *editModeBtn_ = nullptr;
    QToolButton *showGridBtn_ = nullptr;
    QToolButton *snapGridBtn_ = nullptr;
    QSpinBox *gridSizeSpin_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    QList<DashboardTileWidget *> tiles_;
    QPointer<DashboardRuntimeWindow> activeRuntimeWindow_;
    QString selectedTileId_;
    bool editMode_ = true;
    int nextTileNum_ = 1;
    QTimer *refreshTimer_ = nullptr;
};

} // namespace emb
