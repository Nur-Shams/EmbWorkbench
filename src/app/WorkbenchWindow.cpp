#include "app/WorkbenchWindow.h"

#include "views/ChartView.h"
#include "views/ConnectionsView.h"
#include "views/PlaceholderView.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QShortcut>
#include <QStatusBar>
#include <QVBoxLayout>

namespace emb {

WorkbenchWindow::WorkbenchWindow(ThemeManager *themeManager, QWidget *parent)
    : QMainWindow(parent), themeManager_(themeManager) {
    setWindowTitle(QStringLiteral("EmbWorkbench — Embedded Systems Studio (Qt %1)").arg(QString::fromLatin1(qVersion())));
    resize(1380, 860);

    dataBus_ = new DataBus(this);
    transportMgr_ = new TransportManager(dataBus_, this);

    // ---- Central Layout: [ActivityBar | MainSplitter(SideBar | CenterSplitter(Workspace / BottomPanel))] ----
    auto *central = new QWidget(this);
    auto *rootHBox = new QHBoxLayout(central);
    rootHBox->setContentsMargins(0, 0, 0, 0);
    rootHBox->setSpacing(0);

    activityBar_ = new ActivityBar(central);
    rootHBox->addWidget(activityBar_);

    mainHorizontalSplitter_ = new QSplitter(Qt::Horizontal, central);
    mainHorizontalSplitter_->setChildrenCollapsible(false);

    // Side Bar Container
    sideBarContainer_ = new QWidget(mainHorizontalSplitter_);
    sideBarContainer_->setObjectName(QStringLiteral("SideBarContainer"));
    sideBarContainer_->setMinimumWidth(220);
    sideBarContainer_->setMaximumWidth(420);
    auto *sideVBox = new QVBoxLayout(sideBarContainer_);
    sideVBox->setContentsMargins(0, 0, 0, 0);
    sideVBox->setSpacing(0);

    sideBarHeader_ = new QLabel(QStringLiteral("EXPLORER"), sideBarContainer_);
    sideBarHeader_->setObjectName(QStringLiteral("SideBarHeader"));
    sideVBox->addWidget(sideBarHeader_);

    sideBarStack_ = new QStackedWidget(sideBarContainer_);
    sideVBox->addWidget(sideBarStack_, 1);

    // Right side: Central Workspace + Collapsible Bottom Panel
    centerVerticalSplitter_ = new QSplitter(Qt::Vertical, mainHorizontalSplitter_);
    centerVerticalSplitter_->setChildrenCollapsible(false);

    workspaceStack_ = new QStackedWidget(centerVerticalSplitter_);
    terminalPanel_ = new TerminalPanel(transportMgr_, centerVerticalSplitter_);
    terminalPanel_->setMinimumHeight(140);

    centerVerticalSplitter_->addWidget(workspaceStack_);
    centerVerticalSplitter_->addWidget(terminalPanel_);
    centerVerticalSplitter_->setStretchFactor(0, 3);
    centerVerticalSplitter_->setStretchFactor(1, 1);
    centerVerticalSplitter_->setSizes({580, 220});

    mainHorizontalSplitter_->addWidget(sideBarContainer_);
    mainHorizontalSplitter_->addWidget(centerVerticalSplitter_);
    mainHorizontalSplitter_->setStretchFactor(0, 0);
    mainHorizontalSplitter_->setStretchFactor(1, 1);
    mainHorizontalSplitter_->setSizes({270, 1060});

    rootHBox->addWidget(mainHorizontalSplitter_, 1);
    setCentralWidget(central);

    setupMenuBar();
    setupStatusBar();
    registerDefaultModules();

    // Signals
    connect(activityBar_, &ActivityBar::activitySelected, this, &WorkbenchWindow::onActivitySelected);
    connect(activityBar_, &ActivityBar::activeActivityReclicked, this, [this](int) { onToggleSideBar(); });
    connect(activityBar_, &ActivityBar::toggleTerminalRequested, this, &WorkbenchWindow::onToggleBottomPanel);
    connect(activityBar_, &ActivityBar::toggleThemeRequested, themeManager_, &ThemeManager::toggle);

    connect(transportMgr_, &TransportManager::throughputUpdated, this, &WorkbenchWindow::onThroughputUpdated);
    connect(dataBus_, &DataBus::channelAdded, this, &WorkbenchWindow::onChannelCountChanged);
    connect(dataBus_, &DataBus::channelsCleared, this, &WorkbenchWindow::onChannelCountChanged);

    if (chartModulePtr_) {
        chartModulePtr_->applyTheme(themeManager_->isDark());
        connect(themeManager_, &ThemeManager::themeChanged, chartModulePtr_, &ChartModule::applyTheme);
    }

    // VS Code-familiar shortcuts
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+B")), this, SLOT(onToggleSideBar()));
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+J")), this, SLOT(onToggleBottomPanel()));

    if (!modules_.empty()) {
        activityBar_->setActiveIndex(0);
    }

    terminalPanel_->appendLog(QStringLiteral("INFO"), QStringLiteral("workbench"),
                              QStringLiteral("EmbWorkbench Phase 0 initialized on Qt %1").arg(QString::fromLatin1(qVersion())));
}

WorkbenchWindow::~WorkbenchWindow() = default;

void WorkbenchWindow::setupMenuBar() {
    auto *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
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
    // 1. Connections & Network Interfaces (Active in Phase 0)
    registerModule(std::make_unique<ConnectionsModule>(transportMgr_, this));

    // 2. Universal Charts (Active in Phase 0)
    auto charts = std::make_unique<ChartModule>(dataBus_, this);
    chartModulePtr_ = charts.get();
    registerModule(std::move(charts));

    // 3. MQTT Client (Phase 2)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("mqtt"),
        QStringLiteral("MQTT Client"),
        QStringLiteral("Phase 2"),
        QStringLiteral("MQTT 3.1.1 / 5.0 client with live hierarchical topic tree, payload inspector, and direct DataBus chart binding."),
        QStringList{
            QStringLiteral("Multi-broker profiles with TLS/mTLS & authentication (Eclipse Paho)"),
            QStringLiteral("Hierarchical live Topic Tree with message rates & QoS/retained badges"),
            QStringLiteral("One-click JSON path extraction directly onto Universal Charts"),
            QStringLiteral("Reusable publish command templates for MCU control")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<circle cx='6' cy='18' r='2.5'/>"
            "<path d='M6 11a7 7 0 0 1 7 7M6 5a13 13 0 0 1 13 13'/>"
            "</svg>"),
        this));

    // 4. FIR & IIR Filter Lab (Phase 3)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("filter_lab"),
        QStringLiteral("FIR & IIR Filter Lab"),
        QStringLiteral("Phase 3"),
        QStringLiteral("Design FIR/IIR filters, inspect responses and fixed-point quantization, push coefficients live to remote MCUs, and compare Raw vs. Hardware Filtered streams."),
        QStringList{
            QStringLiteral("FIR (Windowed-Sinc, Kaiser, Parks-McClellan) & IIR (Butterworth, Chebyshev, Elliptic, Notch SOS)"),
            QStringLiteral("Magnitude, Phase, Group Delay, Impulse/Step, and Z-Plane Pole-Zero plots"),
            QStringLiteral("Float32 / Q15 / Q31 quantization analysis + CMSIS-DSP C header export"),
            QStringLiteral("Live coefficient push to remote embedded hardware & synchronized Raw vs. Filtered viewer")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<path d='M3 16c3 0 4-10 7-10s4 10 11 10'/>"
            "<path d='M3 20h18'/>"
            "</svg>"),
        this));

    // 5. DFSDM Audio & Directional Mapping (Phase 4)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("dfsdm_audio"),
        QStringLiteral("DFSDM Audio & DoA"),
        QStringLiteral("Phase 4"),
        QStringLiteral("Real-time FFT spectrum analyzer, waterfall spectrogram, MEMS microphone array directional source mapping, DFSDM register tuning, and noise cancellation."),
        QStringList{
            QStringLiteral("High-rate multi-channel PCM stream decoder + live speaker monitor & WAV capture"),
            QStringLiteral("Real-time FFT Magnitude + Waterfall Spectrogram (PocketFFT + QCPColorMap)"),
            QStringLiteral("Directional Audio Source Mapping (GCC-PHAT / SRP-PHAT 360° Polar Radar & 2D Heatmap)"),
            QStringLiteral("Live DFSDM/MEMS controls (Sinc order, FOSR/IOSR, bit-shift overflow calculator, gain, HPF)"),
            QStringLiteral("Hybrid HW/SW Noise Cancellation toolkit (LMS/NLMS, Spectral Subtraction, Wiener)")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<path d='M12 3a3 3 0 0 1 3 3v5a3 3 0 0 1-6 0V6a3 3 0 0 1 3-3z'/>"
            "<path d='M19 10v1a7 7 0 0 1-14 0v-1M12 18v3M8 21h8'/>"
            "</svg>"),
        this));

    // 6. Node Flow Editor (Phase 5)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("node_flow"),
        QStringLiteral("Node Flow Editor"),
        QStringLiteral("Phase 5"),
        QStringLiteral("Node-RED–style visual dataflow graph connecting Serial, TCP, UDP, MQTT, DSP filters, QJSEngine scripts, charts, and custom controls."),
        QStringList{
            QStringLiteral("Typed dataflow ports (Bytes, Number, SampleArray, AudioFrame, JSON, Trigger)"),
            QStringLiteral("Transport In/Out nodes for Serial, TCP, UDP, and MQTT"),
            QStringLiteral("DSP, Threshold, Router, Debug Probe, and inline QJSEngine script nodes"),
            QStringLiteral("Save/load shareable .flow.json workspace graphs")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<rect x='3' y='4' width='6' height='6' rx='1.5'/>"
            "<rect x='15' y='4' width='6' height='6' rx='1.5'/>"
            "<rect x='9' y='15' width='6' height='6' rx='1.5'/>"
            "<path d='M9 7h6M6 10v3a2 2 0 0 0 2 2h1M18 10v3a2 2 0 0 1-2 2h-1'/>"
            "</svg>"),
        this));

    // 7. LabVIEW-Style Custom Dashboard (Phase 5)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("dashboard"),
        QStringLiteral("Custom Dashboard"),
        QStringLiteral("Phase 5"),
        QStringLiteral("LabVIEW–style drag-and-drop front panel builder to create custom buttons, sliders, knobs, gauges, LEDs, and live plots bound to your embedded device."),
        QStringList{
            QStringLiteral("Switchable Edit Mode (snap grid + property inspector) and Run Mode"),
            QStringLiteral("Knobs, Sliders, Buttons, LEDs, Radial Gauges, VU Meters, Mini-Plots, Macro Grids"),
            QStringLiteral("Direct bidirectional binding to DataBus channels, Node Flows, and MCU commands")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<rect x='3' y='3' width='8' height='8' rx='1.5'/>"
            "<rect x='13' y='3' width='8' height='5' rx='1.5'/>"
            "<rect x='13' y='10' width='8' height='11' rx='1.5'/>"
            "<rect x='3' y='13' width='8' height='8' rx='1.5'/>"
            "</svg>"),
        this));

    // 8. Logs & Session Replay (Phase 6)
    registerModule(std::make_unique<PlaceholderModule>(
        QStringLiteral("logs_replay"),
        QStringLiteral("Logs & Replay"),
        QStringLiteral("Phase 6"),
        QStringLiteral("High-speed multi-channel session recorder and synchronized playback for CSV, multi-channel WAV, JSONL, and raw binary captures."),
        QStringList{
            QStringLiteral("Zero-drop asynchronous recording to CSV, WAV, and raw binary formats"),
            QStringLiteral("Time-scrubbing offline replay directly back into DataBus & DSP modules"),
            QStringLiteral("Automated hardware-in-the-loop capture triggers")
        },
        QStringLiteral(
            "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
            "<path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z'/>"
            "<path d='M14 2v6h6M8 13h8M8 17h6'/>"
            "</svg>"),
        this));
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

} // namespace emb
