#pragma once

#include "core/ModuleInterface.h"

#include <QStringList>
#include <QWidget>

namespace emb {

/**
 * Clean placeholder module implementing IWorkbenchModule for planned phases
 * (MQTT, Filter Lab, DFSDM Audio, Node Flow, Dashboard, Logs) so the full
 * VS Code-style Activity Bar is navigable from Phase 0 onward.
 */
class PlaceholderModule : public IWorkbenchModule {
public:
    PlaceholderModule(QString id,
                      QString title,
                      QString phaseTag,
                      QString summary,
                      QStringList plannedFeatures,
                      QString iconSvg,
                      QWidget *parent = nullptr);

    QString id() const override { return id_; }
    QString title() const override { return title_; }
    QString tooltip() const override { return title_; }
    QString iconSvg() const override { return iconSvg_; }

    QWidget *sideBarWidget() override { return sideBar_; }
    QWidget *mainWidget() override { return mainView_; }

private:
    QString id_;
    QString title_;
    QString iconSvg_;
    QWidget *sideBar_ = nullptr;
    QWidget *mainView_ = nullptr;
};

} // namespace emb
