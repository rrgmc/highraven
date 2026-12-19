#include "ui/CollectorCommands.h"

#include "dialogs/CollectorsDialog.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "protocol/ProtocolVersion.h"
#include "secure/OwnerClient.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"

#include <QMenu>
#include <QPointer>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

std::unique_ptr<PinnedClient> ownerOf(const AppPaths &paths)
{
    QString error; // it was never started here
    std::unique_ptr<PinnedClient> client = ownerClient(paths.dataFolder(App::Collector), &error);
    if (client)
        client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return client;
}

} // namespace

bool CollectorCommands::canConnect(CollectorData &data)
{
    return data.choice().watch() != nullptr;
}

// Whether the collector that is shown is the one of this computer. Only there may the UI open
// pairing: the user who compares the numbers sees both of them, or can walk to the other machine.
// Elsewhere it would let whoever sits at one paired machine let another one in, unseen by the
// collector's user.
bool CollectorCommands::isOwn(CollectorData &data)
{
    const CollectorWatch *watch = data.choice().watch();
    const CollectorLink *link = watch ? watch->current() : nullptr;
    return link && link->collector().isLocal;
}

void CollectorCommands::connectTo(CollectorData &data, QWidget *parent)
{
    CollectorWatch *watch = data.choice().watch();
    if (!watch)
        return;
    ConnectDialog dialog(watch->paths(), parent);
    if (dialog.exec() == QDialog::Accepted)
        watch->lookNow();
}

void CollectorCommands::showCollectors(CollectorData &data, QWidget *parent)
{
    if (CollectorWatch *watch = data.choice().watch())
        CollectorsDialog(*watch, watch->paths(), parent).exec();
}

void CollectorCommands::showMachines(CollectorData &data, QWidget *parent)
{
    MachinesDialog::OwnerClient owner;
    if (isOwn(data))
        owner = [paths = data.choice().watch()->paths()] { return ownerOf(paths); };
    MachinesDialog(data.choice().client(), data.collectorName(), owner, parent).exec();
}

void CollectorCommands::pairMachine(CollectorData &data, QWidget *parent)
{
    if (!isOwn(data))
        return;
    if (auto owner = ownerOf(data.choice().watch()->paths()))
        PairMachineDialog(std::move(owner), parent).exec();
}

void CollectorCommands::fill(QMenu *menu, CollectorData &data)
{
    const QPointer<QWidget> parent = menu->parentWidget();
    const auto add = [&](const QString &text, const QString &name, auto command) {
        QAction *action = menu->addAction(text, &data, [&data, parent, command] {
            command(data, parent ? parent->window() : nullptr);
        });
        action->setObjectName(name);
        action->setMenuRole(QAction::NoRole);
    };
    if (canConnect(data)) {
        add(tr("Connect to a Collector..."), u"connectCollector"_s, &CollectorCommands::connectTo);
        add(tr("Collectors..."), u"collectors"_s, &CollectorCommands::showCollectors);
    }
    if (isOwn(data))
        add(tr("Pair a Machine..."), u"pairMachine"_s, &CollectorCommands::pairMachine);
    if (data.client().state() == CollectorClient::State::Connected)
        add(tr("Paired Machines..."), u"pairedMachines"_s, &CollectorCommands::showMachines);
}

} // namespace highraven
