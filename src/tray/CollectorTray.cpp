#include "tray/CollectorTray.h"

#include "collector/Collector.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "tray/TrayDialog.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::CollectorTray)
};

Tray::Switch autostart(Collector &collector)
{
    return {.text = Tr::tr("Start when I &sign in"),
            .state = [&collector]() -> std::optional<bool> {
                if (!collector.autostart())
                    return std::nullopt;
                return collector.autostart()->state() == Autostart::State::On;
            },
            .set =
                [&collector](bool on) {
                    QString error;
                    collector.autostart()->setOn(on, &error);
                    return error;
                }};
}

// docs/design.md, "Pairing a machine".
Tray::Command pairMachine(const AppPaths &paths)
{
    return {.text = Tr::tr("&Pair a Machine..."),
            .run = TrayDialog([paths]() -> std::unique_ptr<QDialog> {
                auto owner = PairMachineDialog::ownerOf(paths);
                return owner ? std::make_unique<PairMachineDialog>(std::move(owner)) : nullptr;
            })};
}

Tray::Command pairedMachines(const Collector &collector, const AppPaths &paths)
{
    return {.text = Tr::tr("Paired &Machines..."),
            .run = TrayDialog([&collector, paths]() -> std::unique_ptr<QDialog> {
                auto owner = PairMachineDialog::ownerOf(paths);
                if (!owner)
                    return nullptr;
                auto dialog =
                    std::make_unique<MachinesDialog>(owner.get(), collector.name(), [paths] {
                        return PairMachineDialog::ownerOf(paths);
                    });
                owner.release()->setParent(dialog.get());
                return dialog;
            })};
}

Tray::Command forgeTokens(const Collector &collector, const AppPaths &paths)
{
    return {.text = Tr::tr("&GitHub and GitLab..."),
            .run = TrayDialog([&collector, paths]() -> std::unique_ptr<QDialog> {
                auto owner = PairMachineDialog::ownerOf(paths);
                if (!owner)
                    return nullptr;
                auto dialog = std::make_unique<ForgeTokensDialog>(owner.get(), collector.name());
                owner.release()->setParent(dialog.get());
                return dialog;
            })};
}

} // namespace

Tray::Program collectorTray(Collector &collector, const AppPaths &paths)
{
    return {.app = App::Collector,
            .name = paths.titled(QStringLiteral("High Raven Collector")),
            .look = [&collector] { return collectorView(collector.status()); },
            .openUi = [&collector] { collector.openUi(); },
            .commands = {pairMachine(paths), pairedMachines(collector, paths),
                         forgeTokens(collector, paths)},
            .switches = {autostart(collector)},
            .stopText = Tr::tr("S&top the collector"),
            .stop = [] { QCoreApplication::quit(); }};
}

} // namespace highraven
