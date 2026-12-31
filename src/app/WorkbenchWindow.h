#pragma once

#include "app/ActivityBar.h"
#include "app/ThemeManager.h"
#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "transports/TransportManager.h"
#include "views/TerminalPanel.h"

#include <QLabel>
#include <QMainWindow>
#include <QSplitter>
#include <QStackedWidget>
#include <memory>
#include <vector>

namespace emb {

class ChartModule;

/**
 * VS Code-style top-level Workbench window:
 *   - Left Activity Bar (process tabs)
 *   - Collapsible Primary Side Bar (context explorer per module)
 *   - Central Workspace (active module view)
 *   - Collapsible Bottom Panel (Terminal / HEX / Output Log)
 *   - Live Status Bar (active links, RX/TX throughput, DataBus channels, Qt version)
 */
class WorkbenchWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit WorkbenchWindow(ThemeManager *themeManager, QWidget *parent = nullptr);
    ~WorkbenchWindow() override;

    void registerModule(std::unique_ptr<IWorkbenchModule> module);
    void selectModule(int index);

    DataBus *dataBus() const { return dataBus_; }
    TransportManager *transportManager() const { return transportMgr_; }

private slots:
    void onActivitySelected(int index);
    void onToggleSideBar();
    void onToggleBottomPanel();
    void onThroughputUpdated(const emb::ThroughputStats &stats);
    void onChannelCountChanged();

private:
    void setupMenuBar();
    void setupStatusBar();
    void registerDefaultModules();

    ThemeManager *themeManager_;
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

    // Status bar widgets
    QLabel *statusConnLabel_ = nullptr;
    QLabel *statusRateLabel_ = nullptr;
    QLabel *statusChannelsLabel_ = nullptr;
    QLabel *statusQtLabel_ = nullptr;

    ChartModule *chartModulePtr_ = nullptr;
    std::vector<std::unique_ptr<IWorkbenchModule>> modules_;
};

} // namespace emb
