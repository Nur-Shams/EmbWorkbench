#include "views/TerminalPanel.h"

#include <QDateTime>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>

namespace emb {

TerminalPanel::TerminalPanel(TransportManager *transportMgr, QWidget *parent)
    : QWidget(parent), transportMgr_(transportMgr) {
    setObjectName(QStringLiteral("BottomPanel"));

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    tabs_ = new QTabWidget(this);
    tabs_->setDocumentMode(true);

    // ---- Tab 1: Raw Terminal (ASCII / Hex) + TX Composer ----
    auto *termPage = new QWidget(this);
    auto *termLayout = new QVBoxLayout(termPage);
    termLayout->setContentsMargins(8, 6, 8, 6);
    termLayout->setSpacing(6);

    auto *toolRow = new QHBoxLayout();
    toolRow->setSpacing(8);

    displayModeCombo_ = new QComboBox(this);
    displayModeCombo_->addItems({QStringLiteral("ASCII"), QStringLiteral("HEX")});

    timestampCheck_ = new QCheckBox(QStringLiteral("Timestamps"), this);
    timestampCheck_->setChecked(true);

    autoScrollCheck_ = new QCheckBox(QStringLiteral("Auto-scroll"), this);
    autoScrollCheck_->setChecked(true);

    auto *clearBtn = new QPushButton(QStringLiteral("Clear"), this);
    clearBtn->setProperty("secondary", true);

    toolRow->addWidget(new QLabel(QStringLiteral("View:"), this));
    toolRow->addWidget(displayModeCombo_);
    toolRow->addWidget(timestampCheck_);
    toolRow->addWidget(autoScrollCheck_);
    toolRow->addStretch();
    toolRow->addWidget(clearBtn);
    termLayout->addLayout(toolRow);

    terminalOutput_ = new CodeEditor(this);
    terminalOutput_->setReadOnly(true);
    terminalOutput_->setMaximumBlockCount(5000);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(10);
    terminalOutput_->setFont(mono);
    highlighter_ = new Highlighter(terminalOutput_->document());
    termLayout->addWidget(terminalOutput_, 1);

    auto *txRow = new QHBoxLayout();
    txRow->setSpacing(6);

    sessionCombo_ = new QComboBox(this);
    sessionCombo_->setMinimumWidth(160);

    txInput_ = new QLineEdit(this);
    txInput_->setPlaceholderText(QStringLiteral("Send command or hex bytes (e.g. AA 55 01)..."));
    txInput_->setFont(mono);

    lineEndingCombo_ = new QComboBox(this);
    lineEndingCombo_->addItems({QStringLiteral("LF (\\n)"),
                                QStringLiteral("CRLF (\\r\\n)"),
                                QStringLiteral("None"),
                                QStringLiteral("HEX Bytes")});

    auto *sendBtn = new QPushButton(QStringLiteral("Send"), this);

    txRow->addWidget(new QLabel(QStringLiteral("Target:"), this));
    txRow->addWidget(sessionCombo_);
    txRow->addWidget(txInput_, 1);
    txRow->addWidget(lineEndingCombo_);
    txRow->addWidget(sendBtn);
    termLayout->addLayout(txRow);

    tabs_->addTab(termPage, QStringLiteral("TERMINAL"));

    // ---- Tab 2: Output Log ----
    auto *logPage = new QWidget(this);
    auto *logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(8, 6, 8, 6);

    logOutput_ = new QPlainTextEdit(this);
    logOutput_->setReadOnly(true);
    logOutput_->setMaximumBlockCount(2000);
    logOutput_->setFont(mono);
    logLayout->addWidget(logOutput_);

    tabs_->addTab(logPage, QStringLiteral("OUTPUT"));

    rootLayout->addWidget(tabs_);

    connect(clearBtn, &QPushButton::clicked, terminalOutput_, &QPlainTextEdit::clear);
    connect(sendBtn, &QPushButton::clicked, this, &TerminalPanel::onSendClicked);
    connect(txInput_, &QLineEdit::returnPressed, this, &TerminalPanel::onSendClicked);

    connect(transportMgr_, &TransportManager::rawDataReceived, this, &TerminalPanel::appendRawData);
    connect(transportMgr_, &TransportManager::rawDataSent, this, &TerminalPanel::appendSentData);
    connect(transportMgr_, &TransportManager::logMessage, this, &TerminalPanel::appendLog);
    connect(transportMgr_, &TransportManager::sessionsChanged, this, &TerminalPanel::refreshSessions);

    refreshSessions();
}

QString TerminalPanel::formatHex(const QByteArray &data) {
    return QString::fromLatin1(data.toHex(' ').toUpper());
}

void TerminalPanel::appendRawData(const QString &sessionId, const QString &endpoint, const QByteArray &data) {
    if (data.isEmpty()) return;

    QString prefix;
    if (timestampCheck_->isChecked()) {
        prefix = QStringLiteral("[%1] ").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    }
    prefix += QStringLiteral("RX(%1/%2): ").arg(sessionId, endpoint);

    QString body;
    if (displayModeCombo_->currentIndex() == 1) {
        body = formatHex(data);
    } else {
        body = QString::fromUtf8(data).trimmed();
    }

    terminalOutput_->appendPlainText(prefix + body);
    if (autoScrollCheck_->isChecked()) {
        terminalOutput_->verticalScrollBar()->setValue(terminalOutput_->verticalScrollBar()->maximum());
    }
}

void TerminalPanel::appendSentData(const QString &sessionId, const QByteArray &data) {
    QString prefix;
    if (timestampCheck_->isChecked()) {
        prefix = QStringLiteral("[%1] ").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")));
    }
    const QString body = (displayModeCombo_->currentIndex() == 1)
                             ? formatHex(data)
                             : QString::fromUtf8(data).trimmed();
    terminalOutput_->appendPlainText(prefix + QStringLiteral("TX(%1): %2").arg(sessionId, body));
}

void TerminalPanel::appendLog(const QString &level, const QString &source, const QString &message) {
    const QString line = QStringLiteral("[%1] [%2] [%3] %4")
                             .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                                  level,
                                  source,
                                  message);
    logOutput_->appendPlainText(line);
}

void TerminalPanel::refreshSessions() {
    const QString prev = sessionCombo_->currentData().toString();
    sessionCombo_->clear();
    const auto list = transportMgr_->sessions();
    for (const auto &s : list) {
        sessionCombo_->addItem(QStringLiteral("%1 (%2)").arg(s.displayName, s.active ? "ON" : "OFF"), s.id);
    }
    const int idx = sessionCombo_->findData(prev);
    if (idx >= 0) {
        sessionCombo_->setCurrentIndex(idx);
    }
}

void TerminalPanel::onSendClicked() {
    const QString sid = sessionCombo_->currentData().toString();
    if (sid.isEmpty()) {
        appendLog(QStringLiteral("WARN"), QStringLiteral("terminal"),
                  QStringLiteral("No active transport selected for TX."));
        return;
    }

    const QString text = txInput_->text();
    if (text.isEmpty()) return;

    QByteArray payload;
    switch (lineEndingCombo_->currentIndex()) {
    case 0: payload = text.toUtf8() + '\n'; break;
    case 1: payload = text.toUtf8() + "\r\n"; break;
    case 2: payload = text.toUtf8(); break;
    case 3: payload = QByteArray::fromHex(text.toLatin1()); break;
    }

    transportMgr_->sendToTransport(sid, payload);
    txInput_->clear();
}

} // namespace emb
