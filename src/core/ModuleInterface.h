#pragma once

#include <QString>

class QWidget;

namespace emb {

/**
 * Plugin-ready interface for top-level Workbench activity modules.
 * Every left-bar tab (Connections, Charts, MQTT, Filter Lab, DFSDM Audio,
 * Node Flow, Dashboard, Logs) implements this interface so future embedded
 * tools can be added without modifying WorkbenchWindow internals.
 */
class IWorkbenchModule {
public:
    virtual ~IWorkbenchModule() = default;

    virtual QString id() const = 0;
    virtual QString title() const = 0;
    virtual QString tooltip() const = 0;
    virtual QString iconSvg() const = 0;

    virtual QWidget *sideBarWidget() = 0;
    virtual QWidget *mainWidget() = 0;

    virtual void onActivated() {}
};

} // namespace emb
