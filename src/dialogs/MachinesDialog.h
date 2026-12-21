#pragma once

#include "protocol/Machine.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace highraven
{

// The machines that are paired with a collector, with when each was last heard from, and Remove.
// For the collector of this computer also whether each may be a secondary of it, which only its
// owner allows or takes back (docs/protocol.md, "A secondary's token"), unless it is a secondary
// itself; and the answer to a secondary that asks to take its place (docs/protocol.md, "Stepping
// down").
class MachinesDialog : public QDialog
{
    Q_OBJECT

public:
    // Connects to the collector as its owner, to open it for pairing, when it is the one of this
    // computer. Empty for any other: then there is no button for it (docs/design.md, "Pairing a
    // machine").
    using OwnerClient = std::function<std::unique_ptr<PinnedClient>()>;

    // `client` has the UI's token or the owner's, and may go first.
    MachinesDialog(PinnedClient *client, const QString &collector, const OwnerClient &owner,
                   QWidget *parent = nullptr);
    ~MachinesDialog() override;

    // Also for pictures and tests.
    void showMachines(const QList<Machine> &machines);
    // For the tests: how long until it asks again.
    void setPause(std::chrono::milliseconds pause) { m_pause = pause; }

protected:
    void showEvent(QShowEvent *event) override;

private:
    void ask(const QByteArray &method, const QByteArray &path);
    void askRole();
    const Machine *current() const;
    void remove();
    void changeSecondary();
    void stepDown();
    void sendAsOwner(const QByteArray &method, const QByteArray &path, const QJsonObject &body);
    void pair();
    void update();
    void say(const QString &problem);

    const QPointer<PinnedClient> m_client;
    const OwnerClient m_owner;
    QList<Machine> m_machines;
    QTimer m_refresh;
    std::chrono::milliseconds m_pause = std::chrono::seconds(5);
    QTreeWidget *m_list = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_remove = nullptr;
    QPushButton *m_secondary = nullptr; // only with the owner, and not on a secondary
    QPushButton *m_stepDown = nullptr;  // only with the owner, for a machine that asks
};

} // namespace highraven
