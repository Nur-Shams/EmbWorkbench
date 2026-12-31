#include "widgets/Highlighter.h"

#include <utility>

namespace emb {

Highlighter::Highlighter(QTextDocument *parent) : QSyntaxHighlighter(parent) {
    QTextCharFormat errorFmt;
    errorFmt.setForeground(QColor(QStringLiteral("#f44747")));
    errorFmt.setFontWeight(QFont::Bold);
    rules_.push_back({QRegularExpression(QStringLiteral("\\b(ERROR|ERR|FAIL|FAULT|NACK)\\b"),
                                         QRegularExpression::CaseInsensitiveOption),
                      errorFmt});

    QTextCharFormat warnFmt;
    warnFmt.setForeground(QColor(QStringLiteral("#cca700")));
    warnFmt.setFontWeight(QFont::Bold);
    rules_.push_back({QRegularExpression(QStringLiteral("\\b(WARN|WARNING|TIMEOUT)\\b"),
                                         QRegularExpression::CaseInsensitiveOption),
                      warnFmt});

    QTextCharFormat okFmt;
    okFmt.setForeground(QColor(QStringLiteral("#4ec9b0")));
    rules_.push_back({QRegularExpression(QStringLiteral("\\b(OK|ACK|READY|CONNECTED)\\b"),
                                         QRegularExpression::CaseInsensitiveOption),
                      okFmt});

    QTextCharFormat numFmt;
    numFmt.setForeground(QColor(QStringLiteral("#b5cea8")));
    rules_.push_back({QRegularExpression(QStringLiteral("\\b[-+]?\\d+(?:\\.\\d+)?\\b")), numFmt});

    QTextCharFormat quoteFmt;
    quoteFmt.setForeground(QColor(QStringLiteral("#ce9178")));
    rules_.push_back({QRegularExpression(QStringLiteral("\"[^\"]*\"")), quoteFmt});
}

void Highlighter::highlightBlock(const QString &text) {
    for (const HighlightingRule &rule : std::as_const(rules_)) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }
}

} // namespace emb
