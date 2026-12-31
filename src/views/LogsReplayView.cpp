#include "views/LogsReplayView.h"

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVBoxLayout>

namespace emb {

LogsReplayModule::LogsReplayModule(DataBus *dataBus, QWidget *parent)
    : QObject(parent), dataBus_(dataBus) {
    // ---- Side Bar: Recorder & Replay Controls ----
    sideBar_ = new QWidget(parent);
    auto *sbLayout = new QVBoxLayout(sideBar_);
    sbLayout->setContentsMargins(10, 10, 10, 10);
    sbLayout->setSpacing(10);

    auto *recGrp = new QGroupBox(QStringLiteral("Session Recorder"), sideBar_);
    auto *rForm = new QFormLayout(recGrp);
    rForm->setSpacing(6);

    auto *pathRow = new QHBoxLayout();
    const QString defaultFile = QDir::homePath() + QStringLiteral("/emb_session_")
                                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))
                                + QStringLiteral(".csv");
    recordPathEdit_ = new QLineEdit(defaultFile, recGrp);
    auto *browseBtn = new QPushButton(QStringLiteral("..."), recGrp);
    browseBtn->setProperty("secondary", true);
    browseBtn->setMaximumWidth(34);
    pathRow->addWidget(recordPathEdit_, 1);
    pathRow->addWidget(browseBtn);

    formatCombo_ = new QComboBox(recGrp);
    formatCombo_->addItems({QStringLiteral("CSV (channel,time,value)"), QStringLiteral("JSON Lines (.jsonl)")});

    recordBtn_ = new QPushButton(QStringLiteral("Start Recording"), recGrp);
    recordBtn_->setCheckable(true);
    recordStatsLabel_ = new QLabel(QStringLiteral("Idle — 0 rows captured"), recGrp);
    recordStatsLabel_->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 11px;"));

    rForm->addRow(QStringLiteral("Output:"), pathRow);
    rForm->addRow(QStringLiteral("Format:"), formatCombo_);
    rForm->addRow(recordBtn_);
    rForm->addRow(recordStatsLabel_);
    sbLayout->addWidget(recGrp);

    auto *repGrp = new QGroupBox(QStringLiteral("Offline Session Replayer"), sideBar_);
    auto *pForm = new QFormLayout(repGrp);
    pForm->setSpacing(6);

    auto *loadCsvBtn = new QPushButton(QStringLiteral("Load CSV Capture..."), repGrp);
    loadCsvBtn->setProperty("secondary", true);
    replayFileLabel_ = new QLabel(QStringLiteral("No file loaded"), repGrp);
    replayFileLabel_->setWordWrap(true);
    replayFileLabel_->setStyleSheet(QStringLiteral("color: #9e9e9e; font-size: 11px;"));

    speedCombo_ = new QComboBox(repGrp);
    speedCombo_->addItem(QStringLiteral("0.5x"), 0.5);
    speedCombo_->addItem(QStringLiteral("1.0x (Real-Time)"), 1.0);
    speedCombo_->addItem(QStringLiteral("2.0x"), 2.0);
    speedCombo_->addItem(QStringLiteral("5.0x"), 5.0);
    speedCombo_->setCurrentIndex(1);

    loopCheck_ = new QCheckBox(QStringLiteral("Loop Playback"), repGrp);
    loopCheck_->setChecked(true);

    playBtn_ = new QPushButton(QStringLiteral("Play into DataBus"), repGrp);
    playBtn_->setCheckable(true);
    playBtn_->setEnabled(false);

    pForm->addRow(loadCsvBtn);
    pForm->addRow(replayFileLabel_);
    pForm->addRow(QStringLiteral("Speed:"), speedCombo_);
    pForm->addRow(loopCheck_);
    pForm->addRow(playBtn_);
    sbLayout->addWidget(repGrp);
    sbLayout->addStretch();

    // ---- Main View: Live Capture & Replay Data Inspector ----
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(8);

    auto *hdrRow = new QHBoxLayout();
    auto *title = new QLabel(QStringLiteral("Session Capture & Offline Replay Inspector"), mainView_);
    title->setStyleSheet(QStringLiteral("font-weight: 600; font-size: 14px;"));
    replayProgress_ = new QProgressBar(mainView_);
    replayProgress_->setMaximumWidth(240);
    replayProgress_->setRange(0, 100);
    replayProgress_->setValue(0);
    hdrRow->addWidget(title);
    hdrRow->addStretch();
    hdrRow->addWidget(replayProgress_);
    mainLayout->addLayout(hdrRow);

    previewTable_ = new QTableWidget(0, 4, mainView_);
    previewTable_->setHorizontalHeaderLabels({
        QStringLiteral("Channel URI"), QStringLiteral("Timestamp (s)"),
        QStringLiteral("Value"), QStringLiteral("Source")
    });
    previewTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    previewTable_->verticalHeader()->setVisible(false);
    previewTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mainLayout->addWidget(previewTable_, 1);

    recordTimer_ = new QTimer(this);
    recordTimer_->setInterval(50);
    connect(recordTimer_, &QTimer::timeout, this, &LogsReplayModule::onRecordTick);

    replayTimer_ = new QTimer(this);
    replayTimer_->setInterval(40);
    connect(replayTimer_, &QTimer::timeout, this, &LogsReplayModule::onReplayTick);

    connect(browseBtn, &QPushButton::clicked, this, &LogsReplayModule::onBrowseRecordPath);
    connect(recordBtn_, &QPushButton::toggled, this, &LogsReplayModule::onToggleRecording);
    connect(loadCsvBtn, &QPushButton::clicked, this, &LogsReplayModule::onLoadReplayCsv);
    connect(playBtn_, &QPushButton::toggled, this, &LogsReplayModule::onToggleReplay);
}

LogsReplayModule::~LogsReplayModule() {
    if (recordFile_.isOpen()) recordFile_.close();
}

QString LogsReplayModule::iconSvg() const {
    return QStringLiteral(
        "<svg viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
        "<path d='M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z'/>"
        "<path d='M14 2v6h6M8 13h8M8 17h6'/>"
        "</svg>");
}

void LogsReplayModule::onBrowseRecordPath() {
    const QString path = QFileDialog::getSaveFileName(
        mainView_, QStringLiteral("Select Recording Output File"), recordPathEdit_->text(),
        QStringLiteral("CSV (*.csv);;JSON Lines (*.jsonl)"));
    if (!path.isEmpty()) recordPathEdit_->setText(path);
}

void LogsReplayModule::onToggleRecording(bool start) {
    if (start) {
        recordFile_.setFileName(recordPathEdit_->text().trimmed());
        if (!recordFile_.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            recordBtn_->setChecked(false);
            recordStatsLabel_->setText(QStringLiteral("Failed to open output file."));
            return;
        }
        recordStream_.setDevice(&recordFile_);
        if (formatCombo_->currentIndex() == 0) {
            recordStream_ << "channel,timestamp_sec,value\n";
        }
        recordedRows_ = 0;
        recordBtn_->setText(QStringLiteral("Stop Recording"));
        recordBtn_->setProperty("danger", true);
        recordBtn_->style()->polish(recordBtn_);
        recordTimer_->start();
    } else {
        recordTimer_->stop();
        if (recordFile_.isOpen()) {
            recordStream_.flush();
            recordFile_.close();
        }
        recordBtn_->setText(QStringLiteral("Start Recording"));
        recordBtn_->setProperty("danger", false);
        recordBtn_->style()->polish(recordBtn_);
        recordStatsLabel_->setText(QStringLiteral("Saved %1 rows.").arg(recordedRows_));
    }
}

void LogsReplayModule::onRecordTick() {
    if (!recordFile_.isOpen()) return;
    const QStringList uris = dataBus_->channelUris();
    for (const QString &uri : uris) {
        const auto st = dataBus_->channelStats(uri);
        if (st.totalSamples == 0) continue;
        if (formatCombo_->currentIndex() == 0) {
            recordStream_ << uri << ',' << QString::number(st.latestTimestampSec, 'f', 6)
                          << ',' << QString::number(st.latestValue, 'g', 9) << '\n';
        } else {
            QJsonObject o;
            o[QStringLiteral("ch")] = uri;
            o[QStringLiteral("t")] = st.latestTimestampSec;
            o[QStringLiteral("v")] = st.latestValue;
            recordStream_ << QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) << '\n';
        }
        ++recordedRows_;

        if (previewTable_->rowCount() > 200) previewTable_->removeRow(0);
        const int r = previewTable_->rowCount();
        previewTable_->insertRow(r);
        previewTable_->setItem(r, 0, new QTableWidgetItem(uri));
        previewTable_->setItem(r, 1, new QTableWidgetItem(QString::number(st.latestTimestampSec, 'f', 3)));
        previewTable_->setItem(r, 2, new QTableWidgetItem(QString::number(st.latestValue, 'f', 5)));
        previewTable_->setItem(r, 3, new QTableWidgetItem(QStringLiteral("REC")));
    }
    recordStatsLabel_->setText(QStringLiteral("Recording — %1 rows").arg(recordedRows_));
}

void LogsReplayModule::onLoadReplayCsv() {
    const QString path = QFileDialog::getOpenFileName(
        mainView_, QStringLiteral("Open CSV Capture for Replay"), QString(),
        QStringLiteral("CSV Files (*.csv)"));
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    replayRows_.clear();
    previewTable_->setRowCount(0);
    QTextStream in(&f);
    bool first = true;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;
        if (first && line.startsWith(QStringLiteral("channel"))) { first = false; continue; }
        first = false;
        const QStringList cols = line.split(QLatin1Char(','));
        if (cols.size() < 3) continue;
        bool okT = false, okV = false;
        const double t = cols[1].toDouble(&okT);
        const double v = cols[2].toDouble(&okV);
        if (okT && okV) {
            replayRows_.push_back(ReplayRow{cols[0].trimmed(), t, v});
        }
    }

    replayCursor_ = 0;
    replayFileLabel_->setText(QStringLiteral("Loaded %1 rows from %2").arg(replayRows_.size()).arg(QFileInfo(path).fileName()));
    playBtn_->setEnabled(!replayRows_.empty());
    replayProgress_->setMaximum(static_cast<int>(std::max<std::size_t>(1, replayRows_.size())));
    replayProgress_->setValue(0);
}

void LogsReplayModule::onToggleReplay(bool playing) {
    if (playing && !replayRows_.empty()) {
        playBtn_->setText(QStringLiteral("Pause Replay"));
        replayTimer_->start();
    } else {
        replayTimer_->stop();
        playBtn_->setText(QStringLiteral("Play into DataBus"));
    }
}

void LogsReplayModule::onReplayTick() {
    if (replayRows_.empty()) return;
    const int batch = std::max(1, static_cast<int>(std::round(3.0 * speedCombo_->currentData().toDouble())));
    const double nowTs = dataBus_->elapsedSeconds();

    for (int i = 0; i < batch; ++i) {
        if (replayCursor_ >= replayRows_.size()) {
            if (loopCheck_->isChecked()) {
                replayCursor_ = 0;
            } else {
                playBtn_->setChecked(false);
                return;
            }
        }
        const auto &row = replayRows_[replayCursor_++];
        const QString replayUri = QStringLiteral("replay://%1").arg(row.channel.section("://", -1));
        dataBus_->publishSample(replayUri, nowTs, row.value);
    }
    replayProgress_->setValue(static_cast<int>(replayCursor_));
}

} // namespace emb
