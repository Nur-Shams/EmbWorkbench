#include "views/ConnectChartView.h"

#include <QVBoxLayout>

namespace emb {

ConnectChartModule::ConnectChartModule(DataBus *dataBus,
                                       TransportManager *transportMgr,
                                       QWidget *parent)
    : QObject(parent) {
    connections_ = std::make_unique<ConnectionsModule>(transportMgr, parent);
    charts_ = std::make_unique<ChartModule>(dataBus, parent);

    connect(connections_.get(), &ConnectionsModule::openMqttBrokerRequested,
            this, &ConnectChartModule::openMqttBrokerRequested);

    // Unified Side Bar: quick tabs for Active Sessions/Simulator + Live Channels/Plot Controls
    sideBar_ = new QWidget(parent);
    auto *sbLayout = new QVBoxLayout(sideBar_);
    sbLayout->setContentsMargins(0, 0, 0, 0);
    sbLayout->setSpacing(0);

    sideTabs_ = new QTabWidget(sideBar_);
    sideTabs_->setDocumentMode(true);
    sideTabs_->addTab(connections_->sideBarWidget(), QStringLiteral("Sessions"));
    sideTabs_->addTab(charts_->sideBarWidget(), QStringLiteral("Channels"));
    sbLayout->addWidget(sideTabs_);

    // Unified Main Workspace: Live Charts + Serial/TCP/UDP/Network Finder side-by-side tabs
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    mainTabs_ = new QTabWidget(mainView_);
    mainTabs_->setDocumentMode(true);
    mainTabs_->addTab(connections_->mainWidget(), QStringLiteral("Serial / TCP / UDP && Net Finder"));
    mainTabs_->addTab(charts_->mainWidget(), QStringLiteral("Live Charts && Oscilloscope"));
    mainLayout->addWidget(mainTabs_);

    // Sync side bar tab when switching between Connections and Live Charts
    connect(mainTabs_, &QTabWidget::currentChanged, this, [this](int idx) {
        if (sideTabs_ && idx >= 0 && idx < sideTabs_->count()) {
            sideTabs_->setCurrentIndex(idx);
        }
    });
    // Auto-switch to Live Charts tab when Demo Simulator starts or new channels arrive if user is on chart side
    connect(dataBus, &DataBus::channelAdded, this, [this](const QString &uri) {
        if (uri.startsWith(QStringLiteral("sim://")) && mainTabs_->currentIndex() == 0) {
            mainTabs_->setCurrentIndex(1);
        }
    });
}

QString ConnectChartModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<rect x='2.5' y='3.5' width='19' height='14' rx='2'/>"
        "<path d='M6 12l3-3 3 2.5 4.5-4.5 1.5 1.5'/>"
        "<path d='M8 20.5h8M12 17.5v3'/>"
        "</svg>");
}

void ConnectChartModule::applyTheme(bool isDark) {
    if (charts_) charts_->applyTheme(isDark);
}

} // namespace emb
