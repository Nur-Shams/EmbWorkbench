#include "app/WorkbenchWindow.h"

#include "dashboard/DashboardView.h"
#include "nodes/NodeEditorView.h"
#include "views/ChartView.h"
#include "views/ConnectionsView.h"
#include "views/DfsdmAudioView.h"
#include "views/FilterLabView.h"
#include "views/LogsReplayView.h"
#include "views/MqttView.h"

#include <QAction>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenuBar>
#include <QShortcut>
#include <QStatusBar>
#include <QVBoxLayout>

namespace emb {

WorkbenchWindow::WorkbenchWindow(ThemeManager *themeManager, QWidget *parent)
    : QMainWindow(parent), themeManager_(themeManager) {
    setWindowTitle(QStringLiteral("EmbWorkbench — Embedded Systems Studio (Qt %1)").arg(QString::fromLatin1(qVersion())));
    resize(1420, 880);

    dataBus_ = new DataBus(this);
    transportMgr_ = new TransportManager(dataBus_, this);

    auto *central = new QWidget(this);
    auto *rootHBox = new QHBoxLayout(central);
    rootHBox->setContentsMargins(0, 0, 0, 0);
    rootHBox->setSpacing(0);

    activityBar_ = new ActivityBar(central);
    rootHBox->addWidget(activityBar_);

    mainHorizontalSplitter_ = new QSplitter(Qt::Horizontal, central);
    mainHorizontalSplitter_->setChildrenCollapsible(false);

    sideBarContainer_ = new QWidget(mainHorizontalSplitter_);
    sideBarContainer_->setObjectName(QStringLiteral("SideBarContainer"));
    sideBarContainer_->setMinimumWidth(240);
    sideBarContainer_->setMaximumWidth(420);
    auto *sideVBox = new QVBoxLayout(sideBarContainer_);
    sideVBox->setContentsMargins(0, 0, 0, 0);
    sideVBox->setSpacing(0);

    sideBarHeader_ = new QLabel(QStringLiteral("EXPLORER"), sideBarContainer_);
    sideBarHeader_->setObjectName(QStringLiteral("SideBarHeader"));
    sideVBox->addWidget(sideBarHeader_);

    sideBarStack_ = new QStackedWidget(sideBarContainer_);
    sideVBox->addWidget(sideBarStack_, 1);

    centerVerticalSplitter_ = new QSplitter(Qt::Vertical, mainHorizontalSplitter_);
    centerVerticalSplitter_->setChildrenCollapsible(false);

    workspaceStack_ = new QStackedWidget(centerVerticalSplitter_);
    terminalPanel_ = new TerminalPanel(transportMgr_, centerVerticalSplitter_);
    terminalPanel_->setMinimumHeight(140);

    centerVerticalSplitter_->addWidget(workspaceStack_);
    centerVerticalSplitter_->addWidget(terminalPanel_);
    centerVerticalSplitter_->setStretchFactor(0, 3);
    centerVerticalSplitter_->setStretchFactor(1, 1);
    centerVerticalSplitter_->setSizes({610, 210});

    mainHorizontalSplitter_->addWidget(sideBarContainer_);
    mainHorizontalSplitter_->addWidget(centerVerticalSplitter_);
    mainHorizontalSplitter_->setStretchFactor(0, 0);
    mainHorizontalSplitter_->setStretchFactor(1, 1);
    mainHorizontalSplitter_->setSizes({290, 1080});

    rootHBox->addWidget(mainHorizontalSplitter_, 1);
    setCentralWidget(central);

    setupMenuBar();
    setupStatusBar();
    registerDefaultModules();

    connect(activityBar_, &ActivityBar::activitySelected, this, &WorkbenchWindow::onActivitySelected);
    connect(activityBar_, &ActivityBar::activeActivityReclicked, this, [this](int) { onToggleSideBar(); });
    connect(activityBar_, &ActivityBar::toggleTerminalRequested, this, &WorkbenchWindow::onToggleBottomPanel);
    connect(activityBar_, &ActivityBar::toggleThemeRequested, themeManager_, &ThemeManager::toggle);

    connect(transportMgr_, &TransportManager::throughputUpdated, this, &WorkbenchWindow::onThroughputUpdated);
    connect(dataBus_, &DataBus::channelAdded, this, &WorkbenchWindow::onChannelCountChanged);
    connect(dataBus_, &DataBus::channelsCleared, this, &WorkbenchWindow::onChannelCountChanged);

    auto applyAllThemes = [this](bool dark) {
        if (chartModulePtr_) chartModulePtr_->applyTheme(dark);
        if (filterLabPtr_) filterLabPtr_->applyTheme(dark);
        if (dfsdmModulePtr_) dfsdmModulePtr_->applyTheme(dark);
    };
    applyAllThemes(themeManager_->isDark());
    connect(themeManager_, &ThemeManager::themeChanged, this, applyAllThemes);

    new QShortcut(QKeySequence(QStringLiteral("Ctrl+B")), this, SLOT(onToggleSideBar()));
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+J")), this, SLOT(onToggleBottomPanel()));

    if (!modules_.empty()) {
        activityBar_->setActiveIndex(0);
    }

    terminalPanel_->appendLog(QStringLiteral("INFO"), QStringLiteral("workbench"),
                              QStringLiteral("EmbWorkbench v0.1.0 initialized (All 8 modules active on Qt %1)")
                                  .arg(QString::fromLatin1(qVersion())));
}

WorkbenchWindow::~WorkbenchWindow() = default;

void WorkbenchWindow::setupMenuBar() {
    auto *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    auto *openProjAct = fileMenu->addAction(QStringLiteral("Open Workspace Project (.embproj.json)..."));
    openProjAct->setShortcut(QKeySequence::Open);
    connect(openProjAct, &QAction::triggered, this, &WorkbenchWindow::onOpenWorkspaceProject);

    auto *saveProjAct = fileMenu->addAction(QStringLiteral("Save Workspace Project (.embproj.json)..."));
    saveProjAct->setShortcut(QKeySequence::Save);
    connect(saveProjAct, &QAction::triggered, this, &WorkbenchWindow::onSaveWorkspaceProject);

    fileMenu->addSeparator();
    auto *quitAct = fileMenu->addAction(QStringLiteral("Exit"));
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    auto *viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    auto *sideBarAct = viewMenu->addAction(QStringLiteral("Toggle Primary Side Bar (Ctrl+B)"));
    connect(sideBarAct, &QAction::triggered, this, &WorkbenchWindow::onToggleSideBar);
    auto *termAct = viewMenu->addAction(QStringLiteral("Toggle Terminal Panel (Ctrl+J)"));
    connect(termAct, &QAction::triggered, this, &WorkbenchWindow::onToggleBottomPanel);
    viewMenu->addSeparator();
    auto *themeAct = viewMenu->addAction(QStringLiteral("Toggle Dark / Light Theme"));
    connect(themeAct, &QAction::triggered, themeManager_, &ThemeManager::toggle);

    auto *toolsMenu = menuBar()->addMenu(QStringLiteral("&Tools"));
    auto *simAct = toolsMenu->addAction(QStringLiteral("Toggle Demo Telemetry Simulator"));
    simAct->setCheckable(true);
    connect(simAct, &QAction::toggled, transportMgr_, &TransportManager::setSimulatorEnabled);
}

void WorkbenchWindow::setupStatusBar() {
    statusConnLabel_ = new QLabel(QStringLiteral("Links: 0 active"), this);
    statusRateLabel_ = new QLabel(QStringLiteral("RX: 0 B/s  |  TX: 0 B/s"), this);
    statusChannelsLabel_ = new QLabel(QStringLiteral("Channels: 0"), this);
    statusQtLabel_ = new QLabel(QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion())), this);

    statusBar()->addWidget(statusConnLabel_);
    statusBar()->addWidget(statusRateLabel_);
    statusBar()->addWidget(statusChannelsLabel_);
    statusBar()->addPermanentWidget(statusQtLabel_);
}

void WorkbenchWindow::registerModule(std::unique_ptr<IWorkbenchModule> module) {
    if (!module) return;
    sideBarStack_->addWidget(module->sideBarWidget());
    workspaceStack_->addWidget(module->mainWidget());
    const int idx = activityBar_->addActivity(module->id(), module->tooltip(), module->iconSvg());

    if (idx < 9) {
        auto *sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(idx + 1)), this);
        connect(sc, &QShortcut::activated, this, [this, idx]() { selectModule(idx); });
    }
    modules_.push_back(std::move(module));
}

void WorkbenchWindow::selectModule(int index) {
    activityBar_->setActiveIndex(index);
}

void WorkbenchWindow::registerDefaultModules() {
    // 1. Connections & Network Finder
    auto connMod = std::make_unique<ConnectionsModule>(transportMgr_, this);
    auto *connRaw = connMod.get();
    registerModule(std::move(connMod));

    // 2. Universal Charts & Oscilloscope
    auto chartMod = std::make_unique<ChartModule>(dataBus_, this);
    chartModulePtr_ = chartMod.get();
    registerModule(std::move(chartMod));

    // 3. MQTT Client
    auto mqttMod = std::make_unique<MqttModule>(dataBus_, this);
    mqttModulePtr_ = mqttMod.get();
    registerModule(std::move(mqttMod));

    connect(connRaw, &ConnectionsModule::openMqttBrokerRequested, this, [this](const QString &host, quint16 port) {
        if (mqttModulePtr_) {
            mqttModulePtr_->prefillBroker(host, port);
            selectModule(2);
        }
    });

    // 4. FIR & IIR Filter Lab
    auto filterMod = std::make_unique<FilterLabModule>(dataBus_, transportMgr_, this);
    filterLabPtr_ = filterMod.get();
    registerModule(std::move(filterMod));

    // 5. DFSDM Audio Analyzer, Directional Source Mapping & Noise Cancellation
    auto dfsdmMod = std::make_unique<DfsdmAudioModule>(dataBus_, transportMgr_, this);
    dfsdmModulePtr_ = dfsdmMod.get();
    registerModule(std::move(dfsdmMod));

    // 6. Node-RED Style Flow Editor
    auto flowMod = std::make_unique<NodeFlowModule>(dataBus_, transportMgr_, mqttModulePtr_->client(), this);
    nodeFlowPtr_ = flowMod.get();
    registerModule(std::move(flowMod));

    // 7. LabVIEW-Style Custom Dashboard Builder
    auto dashMod = std::make_unique<DashboardModule>(dataBus_, transportMgr_, this);
    dashboardPtr_ = dashMod.get();
    registerModule(std::move(dashMod));

    // 8. Logs & Session Replay
    registerModule(std::make_unique<LogsReplayModule>(dataBus_, this));
}

void WorkbenchWindow::onActivitySelected(int index) {
    if (index < 0 || index >= static_cast<int>(modules_.size())) return;
    sideBarStack_->setCurrentIndex(index);
    workspaceStack_->setCurrentIndex(index);
    sideBarHeader_->setText(modules_[static_cast<std::size_t>(index)]->title().toUpper());
    if (!sideBarContainer_->isVisible()) {
        sideBarContainer_->setVisible(true);
    }
    modules_[static_cast<std::size_t>(index)]->onActivated();
}

void WorkbenchWindow::onToggleSideBar() {
    sideBarContainer_->setVisible(!sideBarContainer_->isVisible());
}

void WorkbenchWindow::onToggleBottomPanel() {
    terminalPanel_->setVisible(!terminalPanel_->isVisible());
}

void WorkbenchWindow::onThroughputUpdated(const ThroughputStats &stats) {
    statusConnLabel_->setText(QStringLiteral("Links: %1 active").arg(stats.activeConnections));

    auto fmtRate = [](double bps) -> QString {
        if (bps >= 1024.0 * 1024.0) return QStringLiteral("%1 MB/s").arg(bps / (1024.0 * 1024.0), 0, 'f', 2);
        if (bps >= 1024.0) return QStringLiteral("%1 KB/s").arg(bps / 1024.0, 0, 'f', 1);
        return QStringLiteral("%1 B/s").arg(bps, 0, 'f', 0);
    };

    statusRateLabel_->setText(QStringLiteral("RX: %1  |  TX: %2")
                                  .arg(fmtRate(stats.rxBytesPerSec), fmtRate(stats.txBytesPerSec)));
}

void WorkbenchWindow::onChannelCountChanged() {
    statusChannelsLabel_->setText(QStringLiteral("Channels: %1").arg(dataBus_->channelUris().size()));
}

void WorkbenchWindow::onSaveWorkspaceProject() {
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save Workspace Project"), QStringLiteral("project.embproj.json"),
        QStringLiteral("EmbWorkbench Project (*.embproj.json *.json)"));
    if (path.isEmpty()) return;

    QJsonObject root;
    root[QStringLiteral("version")] = QStringLiteral("0.1.0");
    root[QStringLiteral("darkTheme")] = themeManager_->isDark();
    root[QStringLiteral("activeTab")] = activityBar_->activeIndex();
    if (nodeFlowPtr_) root[QStringLiteral("nodeFlow")] = nodeFlowPtr_->engine()->toJson();
    if (dashboardPtr_) root[QStringLiteral("dashboard")] = dashboardPtr_->toJson();

    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        terminalPanel_->appendLog(QStringLiteral("INFO"), QStringLiteral("workspace"),
                                  QStringLiteral("Saved workspace project to %1").arg(path));
    }
}

void WorkbenchWindow::onOpenWorkspaceProject() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open Workspace Project"), QString(),
        QStringLiteral("EmbWorkbench Project (*.embproj.json *.json)"));
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject root = doc.object();

    if (root.contains(QStringLiteral("darkTheme"))) {
        themeManager_->setDark(root.value(QStringLiteral("darkTheme")).toBool(true));
    }
    if (nodeFlowPtr_ && root.contains(QStringLiteral("nodeFlow"))) {
        nodeFlowPtr_->engine()->fromJson(root.value(QStringLiteral("nodeFlow")).toObject());
    }
    if (dashboardPtr_ && root.contains(QStringLiteral("dashboard"))) {
        dashboardPtr_->fromJson(root.value(QStringLiteral("dashboard")).toObject());
    }
    if (root.contains(QStringLiteral("activeTab"))) {
        selectModule(root.value(QStringLiteral("activeTab")).toInt(0));
    }
    terminalPanel_->appendLog(QStringLiteral("INFO"), QStringLiteral("workspace"),
                              QStringLiteral("Loaded workspace project from %1").arg(path));
}

} // namespace emb
