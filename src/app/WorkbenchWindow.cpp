#include "app/WorkbenchWindow.h"

#include "app/SettingsDialog.h"
#include "dashboard/DashboardView.h"
#include "nodes/NodeEditorView.h"
#include "views/ConnectChartView.h"
#include "views/DfsdmAudioView.h"
#include "views/FilterLabView.h"
#include "views/LogsReplayView.h"
#include "views/MqttView.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QStatusBar>
#include <QSvgRenderer>
#include <QVBoxLayout>
#include <QWindow>

namespace emb {

WorkbenchWindow::WorkbenchWindow(ThemeManager *themeManager, QWidget *parent)
    : QMainWindow(parent), themeManager_(themeManager) {
    // Frameless top-level window with native minimize/maximize/system-move support
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowSystemMenuHint
                   | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint);
    setMouseTracking(true);
    setWindowTitle(QStringLiteral("EmbWorkbench"));
    resize(1420, 880);

    appSettings_ = new AppSettings(this);
    dataBus_ = new DataBus(this);
    transportMgr_ = new TransportManager(dataBus_, this);

    auto *central = new QWidget(this);
    central->setMouseTracking(true);
    auto *rootHBox = new QHBoxLayout(central);
    rootHBox->setContentsMargins(0, 0, 0, 0);
    rootHBox->setSpacing(0);

    // Qt Creator-style vertical Mode Selector bar
    activityBar_ = new ActivityBar(central);
    rootHBox->addWidget(activityBar_);

    mainHorizontalSplitter_ = new QSplitter(Qt::Horizontal, central);
    mainHorizontalSplitter_->setChildrenCollapsible(false);

    // Qt Creator Navigation Side Bar
    sideBarContainer_ = new QWidget(mainHorizontalSplitter_);
    sideBarContainer_->setObjectName(QStringLiteral("SideBarContainer"));
    sideBarContainer_->setAttribute(Qt::WA_StyledBackground, true);
    sideBarContainer_->setMinimumWidth(210);
    sideBarContainer_->setMaximumWidth(380);
    auto *sideVBox = new QVBoxLayout(sideBarContainer_);
    sideVBox->setContentsMargins(0, 0, 0, 0);
    sideVBox->setSpacing(0);

    sideBarHeader_ = new QLabel(QStringLiteral("MONITOR"), sideBarContainer_);
    sideBarHeader_->setObjectName(QStringLiteral("SideBarHeader"));
    sideVBox->addWidget(sideBarHeader_);

    sideBarStack_ = new QStackedWidget(sideBarContainer_);
    sideVBox->addWidget(sideBarStack_, 1);

    // Central Workspace + Bottom Output / Terminal Pane
    centerVerticalSplitter_ = new QSplitter(Qt::Vertical, mainHorizontalSplitter_);
    centerVerticalSplitter_->setChildrenCollapsible(false);

    workspaceStack_ = new QStackedWidget(centerVerticalSplitter_);
    terminalPanel_ = new TerminalPanel(transportMgr_, centerVerticalSplitter_);
    terminalPanel_->setMinimumHeight(120);

    centerVerticalSplitter_->addWidget(workspaceStack_);
    centerVerticalSplitter_->addWidget(terminalPanel_);
    centerVerticalSplitter_->setStretchFactor(0, 3);
    centerVerticalSplitter_->setStretchFactor(1, 1);
    centerVerticalSplitter_->setSizes({630, 180});

    mainHorizontalSplitter_->addWidget(sideBarContainer_);
    mainHorizontalSplitter_->addWidget(centerVerticalSplitter_);
    mainHorizontalSplitter_->setStretchFactor(0, 0);
    mainHorizontalSplitter_->setStretchFactor(1, 1);
    mainHorizontalSplitter_->setSizes({285, 1085});

    rootHBox->addWidget(mainHorizontalSplitter_, 1);
    setCentralWidget(central);

    setupMenuBar();
    setupStatusBar();
    registerDefaultModules();

    connect(activityBar_, &ActivityBar::activitySelected, this, &WorkbenchWindow::onActivitySelected);
    connect(activityBar_, &ActivityBar::activeActivityReclicked, this, [this](int) { onToggleSideBar(); });
    connect(activityBar_, &ActivityBar::toggleTerminalRequested, this, &WorkbenchWindow::onToggleBottomPanel);
    connect(activityBar_, &ActivityBar::openSettingsRequested, this, &WorkbenchWindow::onOpenSettings);

    connect(transportMgr_, &TransportManager::throughputUpdated, this, &WorkbenchWindow::onThroughputUpdated);
    connect(dataBus_, &DataBus::channelAdded, this, &WorkbenchWindow::onChannelCountChanged);
    connect(dataBus_, &DataBus::channelsCleared, this, &WorkbenchWindow::onChannelCountChanged);

    auto applyAllThemes = [this](bool dark) {
        if (connectChartPtr_) connectChartPtr_->applyTheme(dark);
        if (filterLabPtr_) filterLabPtr_->applyTheme(dark);
        if (dfsdmModulePtr_) dfsdmModulePtr_->applyTheme(dark);
        updateMaximizeButtonIcon();
    };
    applyAllThemes(themeManager_->isDark());
    connect(themeManager_, &ThemeManager::themeChanged, this, applyAllThemes);

    new QShortcut(QKeySequence(QStringLiteral("Ctrl+B")), this, SLOT(onToggleSideBar()));
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+J")), this, SLOT(onToggleBottomPanel()));
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+,")), this, SLOT(onOpenSettings()));

    if (!modules_.empty()) {
        activityBar_->setActiveIndex(0);
    }

    terminalPanel_->appendLog(QStringLiteral("INFO"), QStringLiteral("workbench"),
                              QStringLiteral("EmbWorkbench v%1 initialized (Qt %2 QtCharts + Eigen 3.4)")
                                  .arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion())));
}

WorkbenchWindow::~WorkbenchWindow() = default;

QIcon WorkbenchWindow::makeWindowControlIcon(const QString &svg, const QColor &color) {
    QString colored = svg;
    colored.replace(QStringLiteral("currentColor"), color.name());
    QSvgRenderer r(colored.toUtf8());
    QPixmap pm(36, 36);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    r.render(&painter, QRectF(1, 1, 16, 16));
    return QIcon(pm);
}

void WorkbenchWindow::setupMenuBar() {
    QMenuBar *mb = menuBar();
    mb->setNativeMenuBar(false);
    mb->installEventFilter(this);

    // Top-left brand badge on menu bar
    auto *brandWidget = new QWidget(mb);
    auto *brandLayout = new QHBoxLayout(brandWidget);
    brandLayout->setContentsMargins(8, 0, 10, 0);
    brandLayout->setSpacing(6);
    auto *iconLbl = new QLabel(brandWidget);
    iconLbl->setPixmap(QIcon(QStringLiteral(":/QtSM.ico")).pixmap(16, 16));
    auto *titleLbl = new QLabel(QStringLiteral("EmbWorkbench"), brandWidget);
    titleLbl->setStyleSheet(QStringLiteral("font-weight: 700; color: #41cd52; background: transparent;"));
    brandLayout->addWidget(iconLbl);
    brandLayout->addWidget(titleLbl);
    mb->setCornerWidget(brandWidget, Qt::TopLeftCorner);

    // Standard menus
    auto *fileMenu = mb->addMenu(QStringLiteral("&File"));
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

    auto *viewMenu = mb->addMenu(QStringLiteral("&View"));
    auto *sideBarAct = viewMenu->addAction(QStringLiteral("Toggle Navigation Sidebar (Ctrl+B)"));
    connect(sideBarAct, &QAction::triggered, this, &WorkbenchWindow::onToggleSideBar);
    auto *termAct = viewMenu->addAction(QStringLiteral("Toggle Output / Terminal Pane (Ctrl+J)"));
    connect(termAct, &QAction::triggered, this, &WorkbenchWindow::onToggleBottomPanel);
    viewMenu->addSeparator();
    auto *settingsAct = viewMenu->addAction(QStringLiteral("Settings... (Ctrl+,)"));
    connect(settingsAct, &QAction::triggered, this, &WorkbenchWindow::onOpenSettings);
    auto *themeAct = viewMenu->addAction(QStringLiteral("Toggle Flat Dark / Light Theme"));
    connect(themeAct, &QAction::triggered, themeManager_, &ThemeManager::toggle);

    auto *toolsMenu = mb->addMenu(QStringLiteral("&Tools"));
    auto *simAct = toolsMenu->addAction(QStringLiteral("Toggle Demo Telemetry Simulator"));
    simAct->setCheckable(true);
    connect(simAct, &QAction::toggled, transportMgr_, &TransportManager::setSimulatorEnabled);

    auto *helpMenu = mb->addMenu(QStringLiteral("&Help"));
    auto *creditsAct = helpMenu->addAction(QStringLiteral("About && Credits..."));
    connect(creditsAct, &QAction::triggered, this, &WorkbenchWindow::onShowAboutCredits);

    // Top-right frameless window control buttons (full Windows-standard clickable targets & crisp 16-18px glyphs)
    auto *winControls = new QWidget(mb);
    auto *ctrlLayout = new QHBoxLayout(winControls);
    ctrlLayout->setContentsMargins(0, 0, 0, 0);
    ctrlLayout->setSpacing(0);

    const QString btnCss = QStringLiteral(
        "QToolButton { background: transparent; border: none; padding: 0px; }"
        "QToolButton:hover { background-color: rgba(255,255,255,0.14); }");
    const QString closeCss = QStringLiteral(
        "QToolButton { background: transparent; border: none; padding: 0px; }"
        "QToolButton:hover { background-color: #e81123; }");

    minBtn_ = new QToolButton(winControls);
    minBtn_->setFixedSize(46, 30);
    minBtn_->setIconSize(QSize(18, 18));
    minBtn_->setToolTip(QStringLiteral("Minimize"));
    minBtn_->setStyleSheet(btnCss);

    maxBtn_ = new QToolButton(winControls);
    maxBtn_->setFixedSize(46, 30);
    maxBtn_->setIconSize(QSize(18, 18));
    maxBtn_->setToolTip(QStringLiteral("Maximize / Restore"));
    maxBtn_->setStyleSheet(btnCss);

    closeBtn_ = new QToolButton(winControls);
    closeBtn_->setFixedSize(48, 30);
    closeBtn_->setIconSize(QSize(18, 18));
    closeBtn_->setToolTip(QStringLiteral("Close"));
    closeBtn_->setStyleSheet(closeCss);

    ctrlLayout->addWidget(minBtn_);
    ctrlLayout->addWidget(maxBtn_);
    ctrlLayout->addWidget(closeBtn_);
    mb->setCornerWidget(winControls, Qt::TopRightCorner);

    connect(minBtn_, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maxBtn_, &QToolButton::clicked, this, &WorkbenchWindow::onToggleMaximizeRestore);
    connect(closeBtn_, &QToolButton::clicked, this, &QWidget::close);
    updateMaximizeButtonIcon();
}

void WorkbenchWindow::updateMaximizeButtonIcon() {
    if (!minBtn_ || !maxBtn_ || !closeBtn_) return;
    const QColor fg = themeManager_->isDark() ? QColor(0xe6, 0xe8, 0xec) : QColor(0x22, 0x25, 0x2a);

    minBtn_->setIcon(makeWindowControlIcon(
        QStringLiteral("<svg viewBox='0 0 24 24' stroke='currentColor' stroke-width='2.2' stroke-linecap='round'>"
                       "<line x1='4' y1='13' x2='20' y2='13'/></svg>"),
        fg));

    const QString maxSvg = isMaximized()
        ? QStringLiteral("<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2.0'>"
                         "<rect x='4' y='7' width='12' height='12' rx='1'/>"
                         "<path d='M8 7V4h12v12h-3'/></svg>")
        : QStringLiteral("<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2.0'>"
                         "<rect x='4' y='4' width='16' height='16' rx='1.2'/></svg>");
    maxBtn_->setIcon(makeWindowControlIcon(maxSvg, fg));

    closeBtn_->setIcon(makeWindowControlIcon(
        QStringLiteral("<svg viewBox='0 0 24 24' stroke='currentColor' stroke-width='2.2' stroke-linecap='round'>"
                       "<line x1='5' y1='5' x2='19' y2='19'/><line x1='19' y1='5' x2='5' y2='19'/></svg>"),
        fg));
}

void WorkbenchWindow::onToggleMaximizeRestore() {
    if (isMaximized()) showNormal();
    else showMaximized();
    updateMaximizeButtonIcon();
}

bool WorkbenchWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == menuBar()) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && !menuBar()->actionAt(me->pos())) {
                if (windowHandle()) {
                    windowHandle()->startSystemMove();
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && !menuBar()->actionAt(me->pos())) {
                onToggleMaximizeRestore();
                return true;
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

Qt::Edges WorkbenchWindow::hitTestEdges(const QPoint &pos) const {
    if (isMaximized()) return {};
    constexpr int margin = 6;
    Qt::Edges edges;
    if (pos.x() <= margin) edges |= Qt::LeftEdge;
    else if (pos.x() >= width() - margin) edges |= Qt::RightEdge;
    if (pos.y() <= margin) edges |= Qt::TopEdge;
    else if (pos.y() >= height() - margin) edges |= Qt::BottomEdge;
    return edges;
}

void WorkbenchWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        const Qt::Edges edges = hitTestEdges(event->pos());
        if (edges != Qt::Edges() && windowHandle()) {
            windowHandle()->startSystemResize(edges);
            event->accept();
            return;
        }
    }
    QMainWindow::mousePressEvent(event);
}

void WorkbenchWindow::mouseMoveEvent(QMouseEvent *event) {
    const Qt::Edges edges = hitTestEdges(event->pos());
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeFDiagCursor);
    } else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeBDiagCursor);
    } else if (edges & (Qt::LeftEdge | Qt::RightEdge)) {
        setCursor(Qt::SizeHorCursor);
    } else if (edges & (Qt::TopEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeVerCursor);
    } else {
        unsetCursor();
    }
    QMainWindow::mouseMoveEvent(event);
}

void WorkbenchWindow::changeEvent(QEvent *event) {
    if (event->type() == QEvent::WindowStateChange) {
        updateMaximizeButtonIcon();
    }
    QMainWindow::changeEvent(event);
}

void WorkbenchWindow::setupStatusBar() {
    auto *paneToggleBtn = new QPushButton(QStringLiteral("1 Terminal / Output"), this);
    paneToggleBtn->setProperty("secondary", true);
    paneToggleBtn->setStyleSheet(QStringLiteral("padding: 2px 8px; font-size: 11px;"));
    connect(paneToggleBtn, &QPushButton::clicked, this, &WorkbenchWindow::onToggleBottomPanel);

    statusConnLabel_ = new QLabel(QStringLiteral("Links: 0 active"), this);
    statusRateLabel_ = new QLabel(QStringLiteral("RX: 0 B/s  |  TX: 0 B/s"), this);
    statusChannelsLabel_ = new QLabel(QStringLiteral("Channels: 0"), this);
    statusQtLabel_ = new QLabel(QStringLiteral("Qt %1  |  Eigen 3.4").arg(QString::fromLatin1(qVersion())), this);

    statusBar()->addWidget(paneToggleBtn);
    statusBar()->addWidget(statusConnLabel_);
    statusBar()->addWidget(statusRateLabel_);
    statusBar()->addWidget(statusChannelsLabel_);
    statusBar()->addPermanentWidget(statusQtLabel_);
}

void WorkbenchWindow::registerModule(std::unique_ptr<IWorkbenchModule> module, const QString &shortLabel) {
    if (!module) return;
    sideBarStack_->addWidget(module->sideBarWidget());
    workspaceStack_->addWidget(module->mainWidget());
    const int idx = activityBar_->addActivity(module->id(), shortLabel, module->tooltip(), module->iconSvg());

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
    // 1. Unified Monitor Mode: Serial / TCP / UDP / Network Finder + Multi-Chart QtCharts
    auto ccMod = std::make_unique<ConnectChartModule>(dataBus_, transportMgr_, appSettings_, this);
    connectChartPtr_ = ccMod.get();
    registerModule(std::move(ccMod), QStringLiteral("Monitor"));

    // 2. MQTT Client
    auto mqttMod = std::make_unique<MqttModule>(dataBus_, this);
    mqttModulePtr_ = mqttMod.get();
    registerModule(std::move(mqttMod), QStringLiteral("MQTT"));

    connect(connectChartPtr_, &ConnectChartModule::openMqttBrokerRequested, this, [this](const QString &host, quint16 port) {
        if (mqttModulePtr_) {
            mqttModulePtr_->prefillBroker(host, port);
            selectModule(1);
        }
    });

    // 3. FIR & IIR Filter Lab (QtCharts + Eigen-powered)
    auto filterMod = std::make_unique<FilterLabModule>(dataBus_, transportMgr_, appSettings_, this);
    filterLabPtr_ = filterMod.get();
    registerModule(std::move(filterMod), QStringLiteral("Filter Lab"));

    // 4. DFSDM Audio Analyzer, Directional Source Mapping, Audio Intensity Heatmap & Noise Cancellation
    auto dfsdmMod = std::make_unique<DfsdmAudioModule>(dataBus_, transportMgr_, appSettings_, this);
    dfsdmModulePtr_ = dfsdmMod.get();
    registerModule(std::move(dfsdmMod), QStringLiteral("DFSDM"));

    // 5. Node-RED Style Visual Flow Editor (Eigen Math/Matrix + DSP)
    auto flowMod = std::make_unique<NodeFlowModule>(dataBus_, transportMgr_, mqttModulePtr_->client(), this);
    nodeFlowPtr_ = flowMod.get();
    registerModule(std::move(flowMod), QStringLiteral("Node Flow"));

    // 6. Qt Designer-Style Custom Dashboard Builder + Independent Threaded Runtime
    auto dashMod = std::make_unique<DashboardModule>(dataBus_, transportMgr_, appSettings_, this);
    dashboardPtr_ = dashMod.get();
    registerModule(std::move(dashMod), QStringLiteral("Dashboard"));

    // 7. Logs & Session Replay
    registerModule(std::make_unique<LogsReplayModule>(dataBus_, this), QStringLiteral("Logs"));
}

void WorkbenchWindow::onOpenSettings() {
    SettingsDialog dlg(themeManager_, appSettings_, this);
    dlg.exec();
}

void WorkbenchWindow::onShowAboutCredits() {
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("About EmbWorkbench — Credits"));
    dlg.setMinimumWidth(440);

    auto *vbox = new QVBoxLayout(&dlg);
    vbox->setContentsMargins(20, 20, 20, 18);
    vbox->setSpacing(10);

    auto *hdrRow = new QHBoxLayout();
    auto *iconLbl = new QLabel(&dlg);
    iconLbl->setPixmap(QIcon(QStringLiteral(":/QtSM.ico")).pixmap(42, 42));
    auto *titleBox = new QVBoxLayout();
    auto *nameLbl = new QLabel(QStringLiteral("EmbWorkbench v%1").arg(QCoreApplication::applicationVersion()), &dlg);
    nameLbl->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 700; color: #41cd52;"));
    auto *subLbl = new QLabel(QStringLiteral("Multipurpose Embedded Systems Development Workbench"), &dlg);
    subLbl->setStyleSheet(QStringLiteral("color: #aaaaaa;"));
    titleBox->addWidget(nameLbl);
    titleBox->addWidget(subLbl);
    hdrRow->addWidget(iconLbl);
    hdrRow->addSpacing(10);
    hdrRow->addLayout(titleBox, 1);
    vbox->addLayout(hdrRow);

    auto *sep = new QFrame(&dlg);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QStringLiteral("background-color: #3f3f41; max-height: 1px;"));
    vbox->addWidget(sep);

    auto *creditsTitle = new QLabel(QStringLiteral("Credits"), &dlg);
    creditsTitle->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 600; margin-top: 4px;"));
    vbox->addWidget(creditsTitle);

    auto *authorLbl = new QLabel(
        QStringLiteral("<b>Md. Nur A Shams</b><br>"
                       "Email: <a href='mailto:nurashams313@gmail.com' style='color:#4fc1ff;'>nurashams313@gmail.com</a>"),
        &dlg);
    authorLbl->setOpenExternalLinks(true);
    authorLbl->setTextInteractionFlags(Qt::TextBrowserInteraction);
    vbox->addWidget(authorLbl);

    auto *techLbl = new QLabel(
        QStringLiteral("Built with Qt %1 (Qt Charts), C++20, and Eigen 3.4.")
            .arg(QString::fromLatin1(qVersion())),
        &dlg);
    techLbl->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 11px; margin-top: 6px;"));
    vbox->addWidget(techLbl);

    auto *btnRow = new QHBoxLayout();
    auto *copyBtn = new QPushButton(QStringLiteral("Copy Email"), &dlg);
    copyBtn->setProperty("secondary", true);
    auto *okBtn = new QPushButton(QStringLiteral("Close"), &dlg);
    btnRow->addWidget(copyBtn);
    btnRow->addStretch();
    btnRow->addWidget(okBtn);
    vbox->addLayout(btnRow);

    connect(copyBtn, &QPushButton::clicked, &dlg, []() {
        if (auto *cb = QApplication::clipboard()) {
            cb->setText(QStringLiteral("nurashams313@gmail.com"));
        }
    });
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    dlg.exec();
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
    root[QStringLiteral("version")] = QCoreApplication::applicationVersion();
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
