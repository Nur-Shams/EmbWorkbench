#pragma once

#include "app/ActivityBar.h"
#include "app/ThemeManager.h"
#include "core/AppSettings.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "transports/TransportManager.h"
#include "views/TerminalPanel.h"

#include <QLabel>
#include <QMainWindow>
#include <QPoint>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <memory>
#include <vector>

namespace emb {

class ConnectChartModule;
class MqttModule;
class FilterLabModule;
class DfsdmAudioModule;
class NodeFlowModule;
class DashboardModule;

class WorkbenchWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit WorkbenchWindow(ThemeManager *themeManager, QWidget *parent = nullptr);
    ~WorkbenchWindow() override;

    void registerModule(std::unique_ptr<IWorkbenchModule> module, const QString &shortLabel);
    void selectModule(int index);

    DataBus *dataBus() const { return dataBus_; }
    TransportManager *transportManager() const { return transportMgr_; }
    AppSettings *appSettings() const { return appSettings_; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;

private slots:
    void onActivitySelected(int index);
    void onToggleSideBar();
    void onToggleBottomPanel();
    void onToggleMaximizeRestore();
    void onOpenSettings();
    void onShowAboutCredits();
    void onThroughputUpdated(const emb::ThroughputStats &stats);
    void onChannelCountChanged();
    void onSaveWorkspaceProject();
    void onOpenWorkspaceProject();

private:
    void setupMenuBar();
    void setupStatusBar();
    void registerDefaultModules();
    void updateMaximizeButtonIcon();
    Qt::Edges hitTestEdges(const QPoint &pos) const;
    static QIcon makeWindowControlIcon(const QString &svg, const QColor &color);

    ThemeManager *themeManager_;
    AppSettings *appSettings_ = nullptr;
    DataBus *dataBus_ = nullptr;
    TransportManager *transportMgr_ = nullptr;

    ActivityBar *activityBar_ = nullptr;
    QWidget *sideBarContainer_ = nullptr;
    QLabel *sideBarHeader_ = nullptr;
    QStackedWidget *sideBarStack_ = nullptr;
    QStackedWidget *workspaceStack_ = nullptr;
    TerminalPanel *terminalPanel_ = nullptr;
    QSplitter *mainHorizontalSplitter_ = nullptr;
    QSplitter *centerVerticalSplitter_ = nullptr;

    // Frameless top-right window controls on menu bar
    QToolButton *minBtn_ = nullptr;
    QToolButton *maxBtn_ = nullptr;
    QToolButton *closeBtn_ = nullptr;

    // Status bar widgets
    QLabel *statusConnLabel_ = nullptr;
    QLabel *statusRateLabel_ = nullptr;
    QLabel *statusChannelsLabel_ = nullptr;
    QLabel *statusQtLabel_ = nullptr;

    ConnectChartModule *connectChartPtr_ = nullptr;
    MqttModule *mqttModulePtr_ = nullptr;
    FilterLabModule *filterLabPtr_ = nullptr;
    DfsdmAudioModule *dfsdmModulePtr_ = nullptr;
    NodeFlowModule *nodeFlowPtr_ = nullptr;
    DashboardModule *dashboardPtr_ = nullptr;

    std::vector<std::unique_ptr<IWorkbenchModule>> modules_;
};

} // namespace emb
