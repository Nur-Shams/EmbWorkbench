#include "views/PlaceholderView.h"

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>

namespace emb {

PlaceholderModule::PlaceholderModule(QString id,
                                     QString title,
                                     QString phaseTag,
                                     QString summary,
                                     QStringList plannedFeatures,
                                     QString iconSvg,
                                     QWidget *parent)
    : id_(std::move(id)), title_(std::move(title)), iconSvg_(std::move(iconSvg)) {
    // Side bar explorer panel
    sideBar_ = new QWidget(parent);
    auto *sbLayout = new QVBoxLayout(sideBar_);
    sbLayout->setContentsMargins(12, 12, 12, 12);
    sbLayout->setSpacing(8);

    auto *sbBadge = new QLabel(phaseTag, sideBar_);
    sbBadge->setStyleSheet(QStringLiteral(
        "background-color: #0e639c; color: white; padding: 3px 8px; border-radius: 3px; font-weight: 600;"));
    sbBadge->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    auto *sbDesc = new QLabel(summary, sideBar_);
    sbDesc->setWordWrap(true);
    sbDesc->setStyleSheet(QStringLiteral("color: #9e9e9e;"));

    sbLayout->addWidget(sbBadge);
    sbLayout->addWidget(sbDesc);
    sbLayout->addStretch();

    // Main workspace roadmap card
    mainView_ = new QWidget(parent);
    auto *mainLayout = new QVBoxLayout(mainView_);
    mainLayout->setContentsMargins(32, 32, 32, 32);
    mainLayout->setSpacing(14);

    auto *card = new QFrame(mainView_);
    card->setStyleSheet(QStringLiteral(
        "QFrame { border: 1px solid #3c3c3c; border-radius: 6px; padding: 18px; }"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setSpacing(10);

    auto *heading = new QLabel(QStringLiteral("%1  —  %2").arg(title_, phaseTag), card);
    heading->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 600; border: none; padding: 0;"));
    cardLayout->addWidget(heading);

    auto *sub = new QLabel(summary, card);
    sub->setWordWrap(true);
    sub->setStyleSheet(QStringLiteral("color: #a0a0a0; border: none; padding: 0;"));
    cardLayout->addWidget(sub);

    auto *listTitle = new QLabel(QStringLiteral("Planned Capabilities:"), card);
    listTitle->setStyleSheet(QStringLiteral("font-weight: 600; margin-top: 8px; border: none; padding: 0;"));
    cardLayout->addWidget(listTitle);

    for (const QString &feat : plannedFeatures) {
        auto *item = new QLabel(QStringLiteral("•  %1").arg(feat), card);
        item->setWordWrap(true);
        item->setStyleSheet(QStringLiteral("border: none; padding: 2px 0 2px 8px;"));
        cardLayout->addWidget(item);
    }

    mainLayout->addWidget(card);
    mainLayout->addStretch();
}

} // namespace emb
