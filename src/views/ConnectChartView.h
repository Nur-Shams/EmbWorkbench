#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"
#include "transports/TransportManager.h"
#include "views/ChartView.h"
#include "views/ConnectionsView.h"

#include <QObject>
#include <QTabWidget>
#include <QWidget>
#include <memory>

namespace emb {

/**
 * Unified "Monitor" mode bundling Serial / TCP / UDP / Network Finder
 * together with the Universal Real-Time Charts & Oscilloscope in a single tab.
 */
class ConnectChartModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit ConnectChartModule(DataBus *dataBus,
                                TransportManager *transportMgr,
                                QWidget *parent = nullptr);

    QString id() const override { return QStringLiteral("connect_chart"); }
    QString title() const override { return QStringLiteral("Monitor"); }
    QString tooltip() const override {
        return QStringLiteral("Serial / TCP / UDP Connections, Network Finder & Universal Charts");
    }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

    ConnectionsModule *connections() const { return connections_.get(); }
    ChartModule *charts() const { return charts_.get(); }

public slots:
    void applyTheme(bool isDark);

signals:
    void openMqttBrokerRequested(const QString &host, quint16 port);

private:
    std::unique_ptr<ConnectionsModule> connections_;
    std::unique_ptr<ChartModule> charts_;

    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;
    QTabWidget *sideTabs_ = nullptr;
    QTabWidget *mainTabs_ = nullptr;
};

} // namespace emb
