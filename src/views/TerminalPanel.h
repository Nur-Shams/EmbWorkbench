#pragma once

#include "transports/TransportManager.h"
#include "widgets/CodeEditor.h"
#include "widgets/Highlighter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QWidget>

namespace emb {

class TerminalPanel : public QWidget {
    Q_OBJECT

public:
    explicit TerminalPanel(TransportManager *transportMgr, QWidget *parent = nullptr);

public slots:
    void appendRawData(const QString &sessionId, const QString &endpoint, const QByteArray &data);
    void appendSentData(const QString &sessionId, const QByteArray &data);
    void appendLog(const QString &level, const QString &source, const QString &message);
    void refreshSessions();

private slots:
    void onSendClicked();

private:
    static QString formatHex(const QByteArray &data);

    TransportManager *transportMgr_;
    QTabWidget *tabs_ = nullptr;
    CodeEditor *terminalOutput_ = nullptr;
    Highlighter *highlighter_ = nullptr;
    QPlainTextEdit *logOutput_ = nullptr;

    QComboBox *sessionCombo_ = nullptr;
    QComboBox *displayModeCombo_ = nullptr;
    QComboBox *lineEndingCombo_ = nullptr;
    QCheckBox *timestampCheck_ = nullptr;
    QCheckBox *autoScrollCheck_ = nullptr;
    QLineEdit *txInput_ = nullptr;
};

} // namespace emb
