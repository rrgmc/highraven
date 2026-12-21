#include "tray/CollectorTray.h"

#include "collector/Collector.h"
#include "dialogs/PairMachineDialog.h"
#include "tray/CollectorSettingsDialog.h"
#include "tray/TrayDialog.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::CollectorTray)
};

// docs/design.md, "Pairing a machine".
Tray::Command pairMachine(const AppPaths &paths)
{
    return {.text = Tr::tr("&Pair a Machine..."),
            .run = TrayDialog([paths]() -> std::unique_ptr<QDialog> {
                auto owner = PairMachineDialog::ownerOf(paths);
                return owner ? std::make_unique<PairMachineDialog>(std::move(owner)) : nullptr;
            })};
}

Tray::Command settings(Collector &collector, const AppPaths &paths)
{
    return {.text = Tr::tr("&Settings..."),
            .run = TrayDialog([&collector, paths]() -> std::unique_ptr<QDialog> {
                auto dialog = std::make_unique<CollectorSettingsDialog>(paths, collector.name(),
                                                                        collector.autostart());
                QObject::connect(dialog.get(), &CollectorSettingsDialog::restartWanted, &collector,
                                 &Collector::restart);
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
            .commands = {pairMachine(paths), settings(collector, paths)},
            .switches = {},
            .stopText = Tr::tr("S&top the collector"),
            .stop = [] { QCoreApplication::quit(); }};
}

} // namespace highraven
