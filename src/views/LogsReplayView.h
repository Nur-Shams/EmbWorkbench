#pragma once

#include "core/DataBus.h"
#include "core/ModuleInterface.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QProgressBar>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QWidget>
#include <vector>

namespace emb {

struct ReplayRow {
    QString channel;
    double timestampSec = 0.0;
    double value = 0.0;
};

class LogsReplayModule : public QObject, public IWorkbenchModule {
    Q_OBJECT

public:
    explicit LogsReplayModule(DataBus *dataBus, QWidget *parent = nullptr);
    ~LogsReplayModule() override;

    QString id() const override { return QStringLiteral("logs_replay"); }
    QString title() const override { return QStringLiteral("Logs & Replay"); }
    QString tooltip() const override { return QStringLiteral("Multi-Channel Session Recorder & Offline DataBus Replayer"); }
    QString iconSvg() const override;

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

private slots:
    void onBrowseRecordPath();
    void onToggleRecording(bool start);
    void onRecordTick();
    void onLoadReplayCsv();
    void onToggleReplay(bool playing);
    void onReplayTick();

private:
    DataBus *dataBus_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;

    // Recorder
    QLineEdit *recordPathEdit_ = nullptr;
    QComboBox *formatCombo_ = nullptr;
    QPushButton *recordBtn_ = nullptr;
    QLabel *recordStatsLabel_ = nullptr;
    QFile recordFile_;
    QTextStream recordStream_;
    QTimer *recordTimer_ = nullptr;
    std::uint64_t recordedRows_ = 0;

    // Replayer
    QLabel *replayFileLabel_ = nullptr;
    QComboBox *speedCombo_ = nullptr;
    QCheckBox *loopCheck_ = nullptr;
    QPushButton *playBtn_ = nullptr;
    QProgressBar *replayProgress_ = nullptr;
    QTableWidget *previewTable_ = nullptr;
    QTimer *replayTimer_ = nullptr;

    std::vector<ReplayRow> replayRows_;
    std::size_t replayCursor_ = 0;
};

} // namespace emb
