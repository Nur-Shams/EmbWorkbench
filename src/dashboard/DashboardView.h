#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "transports/TransportManager.h"

#include <QDoubleSpinBox>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

namespace emb {

struct DashboardItemSpec {
    QString id;
    QString kind; // Gauge, Led, Lcd, Slider, Button, MiniPlot
    QString title;
    QString channelUri;
    QString units;
    double minVal = -2.0;
    double maxVal = 2.0;
    double threshold = 0.5;
    QString txCommandTemplate; // e.g. "SET_GAIN={{value}}\n"
    int x = 20;
    int y = 20;
    int w = 220;
    int h = 180;
};

class DashboardTileWidget;

/**
 * LabVIEW-style Custom Front-Panel Dashboard Builder (Edit Mode + Run Mode).
 */
class DashboardModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit DashboardModule(DataBus *dataBus, TransportManager *transportMgr, QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("dashboard"); }
    QString title() const override { return QStringLiteral("Custom Dashboard"); }
    QString tooltip() const override { return QStringLiteral("LabVIEW-Style Custom Control & Visualization Front Panel"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

    QJsonObject toJson() const;
    void fromJson(const QJsonObject &obj);

private slots:
    void onAddWidgetFromPalette(QListWidgetItem *item);
    void onTileSelected(const QString &tileId);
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

    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;
    QWidget *canvas_ = nullptr;

    QListWidget *widgetPalette_ = nullptr;
    QLineEdit *propTitleEdit_ = nullptr;
    QLineEdit *propChannelEdit_ = nullptr;
    QLineEdit *propUnitsEdit_ = nullptr;
    QDoubleSpinBox *propMinSpin_ = nullptr;
    QDoubleSpinBox *propMaxSpin_ = nullptr;
    QLineEdit *propCmdEdit_ = nullptr;
    QPushButton *editModeBtn_ = nullptr;

    QList<DashboardTileWidget *> tiles_;
    QString selectedTileId_;
    bool editMode_ = false;
    int nextTileNum_ = 1;
    QTimer *refreshTimer_ = nullptr;
};

} // namespace emb
