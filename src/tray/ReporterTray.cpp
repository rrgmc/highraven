#include "tray/ReporterTray.h"

#include "dialogs/ConnectDialog.h"
#include "paired/CollectorWatch.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "tray/TrayDialog.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::ReporterTray)
};

Tray::Switch notifications(Reporter &reporter)
{
    return {.text = Tr::tr("Show &notifications"),
            .state = [&reporter]() -> std::optional<bool> {
                if (!reporter.notices().canShow())
                    return std::nullopt;
                return reporter.notices().isOn();
            },
            .set =
                [&reporter](bool on) {
                    QString error;
                    reporter.notices().setOn(on, &error);
                    return error;
                }};
}

Tray::Switch autostart(Reporter &reporter)
{
    return {.text = Tr::tr("Start when I &sign in"),
            .state = [&reporter]() -> std::optional<bool> {
                if (!reporter.autostart())
                    return std::nullopt;
                return reporter.autostart()->state() == Autostart::State::On;
            },
            .set =
                [&reporter](bool on) {
                    QString error;
                    reporter.setAutostart(on, &error);
                    return error;
                }};
}

// docs/design.md, "Pairing a machine".
Tray::Command connectTo(Reporter &reporter, const AppPaths &paths)
{
    return {.text = Tr::tr("&Connect to a Collector..."),
            .run = TrayDialog([&reporter, paths] {
                auto dialog = std::make_unique<ConnectDialog>(paths);
                QObject::connect(dialog.get(), &QDialog::accepted, &reporter,
                                 [&reporter] { reporter.collectors().lookNow(); });
                return dialog;
            })};
}

} // namespace

Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths)
{
    return {.app = App::Reporter,
            .name = paths.titled(QStringLiteral("High Raven Reporter")),
            .look = [&reporter] { return reporterView(reporter.status()); },
            .openUi = [&reporter] { reporter.openUi(); },
            .commands = {connectTo(reporter, paths)},
            .switches = {notifications(reporter), autostart(reporter)},
            .stopText = Tr::tr("S&top Reporter"),
            .stop = [&reporter] { reporter.quitOnPurpose(); }};
}

} // namespace highraven
