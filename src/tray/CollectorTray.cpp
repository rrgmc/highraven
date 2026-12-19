#include "tray/CollectorTray.h"

#include "collector/Collector.h"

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

} // namespace

// "Pair a machine..." (docs/design.md, "Pairing a machine") joins these entries.
Tray::Program collectorTray(Collector &collector, const AppPaths &paths)
{
    return {.app = App::Collector,
            .name = paths.titled(QStringLiteral("High Raven Collector")),
            .look = [&collector] { return collectorView(collector.status()); },
            .openUi = [&collector] { collector.openUi(); },
            .switches = {autostart(collector)},
            .stopText = Tr::tr("S&top the collector"),
            .stop = [] { QCoreApplication::quit(); }};
}

} // namespace highraven
