#pragma once

#include <QObject>

class QMenu;
class QWidget;

namespace highraven
{

class CollectorData;

// What the UI offers about collectors and machines: the dialogs of src/dialogs, for the collector
// that is shown. All do nothing with a choice that has no paired collectors behind it, as in tests.
class CollectorCommands : public QObject
{
    Q_OBJECT

public:
    // Whether there is a list of paired collectors to add to.
    static bool canConnect(CollectorData &data);

    static void connectTo(CollectorData &data, QWidget *parent);      // "Connect to a Collector…"
    static void showCollectors(CollectorData &data, QWidget *parent); // their order and addresses
    static void showMachines(CollectorData &data, QWidget *parent);   // of the collector in use
    // The collector's tokens for GitHub and GitLab.
    static void showForgeTokens(CollectorData &data, QWidget *parent);
    static void pairMachine(CollectorData &data, QWidget *parent); // with this computer's own

    // "Pause Updates", or what takes it back.
    static QString pauseText(bool isPaused);

    // Adds all of these that fit.
    static void fill(QMenu *menu, CollectorData &data);

private:
    static bool isOwn(CollectorData &data);
};

} // namespace highraven
