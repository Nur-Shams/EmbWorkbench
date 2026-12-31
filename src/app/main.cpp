#include "app/ThemeManager.h"
#include "app/WorkbenchWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QPixmap>
#include <QTimer>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("EmbWorkbench"));
    app.setApplicationName(QStringLiteral("EmbWorkbench"));
    app.setApplicationVersion(QStringLiteral("2.0.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/QtSM.ico")));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral("Multipurpose Embedded Development Workbench"));
    cli.addHelpOption();
    cli.addVersionOption();

    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Start with virtual telemetry simulator enabled"));
    QCommandLineOption tabOpt(QStringLiteral("tab"), QStringLiteral("Initial activity tab index (0-7)"), QStringLiteral("index"), QStringLiteral("0"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Capture window screenshot to file and exit"), QStringLiteral("path"));
    cli.addOption(demoOpt);
    cli.addOption(tabOpt);
    cli.addOption(shotOpt);
    cli.process(app);

    emb::ThemeManager themeManager(&app);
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
