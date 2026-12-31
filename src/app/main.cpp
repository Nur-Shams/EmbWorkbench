#include "app/ThemeManager.h"
#include "app/WorkbenchWindow.h"
#include "core/AppSettings.h"
#include "dashboard/DashboardView.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QPixmap>
#include <QTimer>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("EmbWorkbench"));
    app.setApplicationName(QStringLiteral("EmbWorkbench"));
    app.setApplicationVersion(QStringLiteral("0.4.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/QtSM.ico")));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Multipurpose Embedded Development Workbench"));
    cli.addHelpOption();
    cli.addVersionOption();

    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Start with virtual telemetry simulator enabled"));
    QCommandLineOption tabOpt(QStringLiteral("tab"), QStringLiteral("Initial activity tab index (0-6)"), QStringLiteral("index"), QStringLiteral("0"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Capture window screenshot to file and exit"), QStringLiteral("path"));
    QCommandLineOption runDashOpt(QStringLiteral("run-dashboard"),
                                  QStringLiteral("Launch a standalone dashboard runtime window from a .dashboard.json file"),
                                  QStringLiteral("path"));
    cli.addOption(demoOpt);
    cli.addOption(tabOpt);
    cli.addOption(shotOpt);
    cli.addOption(runDashOpt);
    cli.process(app);

    emb::ThemeManager themeManager(&app);

    // Standalone Dashboard Runtime entry point (foundation for future independent bundled apps)
    if (cli.isSet(runDashOpt)) {
        emb::AppSettings settings(&app);
        emb::DataBus bus(&app);
        emb::TransportManager tm(&bus, &app);
        if (cli.isSet(demoOpt)) tm.setSimulatorEnabled(true);
        auto *runtimeWin = emb::DashboardRuntimeWindow::launchFromFile(
            cli.value(runDashOpt), &bus, &tm, &settings);
        if (!runtimeWin) return 1;
        return app.exec();
    }

    emb::WorkbenchWindow window(&themeManager);

    if (cli.isSet(demoOpt)) {
        window.transportManager()->setSimulatorEnabled(true);
    }

    bool tabOk = false;
    const int initialTab = cli.value(tabOpt).toInt(&tabOk);
    if (tabOk && initialTab >= 0) {
        window.selectModule(initialTab);
    }

    window.show();

    if (cli.isSet(shotOpt)) {
        const QString outPath = cli.value(shotOpt);
        QTimer::singleShot(1200, &window, [&window, outPath, &app]() {
            const QPixmap pm = window.grab();
            pm.save(outPath);
            app.quit();
        });
    }

    return app.exec();
}
