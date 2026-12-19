#include "tray/ReporterTray.h"

#include "dialogs/ConnectDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/core/SystemChanges.h"
#include "reporter/AgentFolders.h"
#include "reporter/AgentSetup.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "tray/AgentsDialog.h"
#include "tray/TrayDialog.h"

#include <QCoreApplication>
#include <QDir>
#include <QTimer>

namespace highraven
{

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::ReporterTray)
};

// For an entry of the menu, where "&" would mark a key.
QString shortened(const QString &name)
{
    constexpr qsizetype kMost = 30;
    QString text = name;
    if (text.size() > kMost)
        text = text.first(kMost - 3) + QStringLiteral("...");
    return text.replace(u'&', QStringLiteral("&&"));
}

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

// Grey without the notifications that it is about.
Tray::Switch onlyInUse(Reporter &reporter)
{
    return {.text = Tr::tr("Only &when I use this computer"),
            .state = [&reporter]() -> std::optional<bool> {
                const Notices &notices = reporter.notices();
                if (!notices.canShow() || !notices.isOn())
                    return std::nullopt;
                return notices.isOnlyInUse();
            },
            .set =
                [&reporter](bool on) {
                    QString error;
                    reporter.notices().setOnlyInUse(on, &error);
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

// docs/design.md, "The main collector".
Tray::Command useOffered(Reporter &reporter)
{
    return {.text = {},
            .run =
                [&reporter] {
                    CollectorWatch &collectors = reporter.collectors();
                    const CollectorLink *offered = collectors.offered();
                    QString error;
                    if (offered && !collectors.useInstead(offered->id(), &error))
                        qWarning("cannot use another collector: %s", qPrintable(error));
                },
            .changingText =
                [&reporter] {
                    const CollectorWatch &collectors = reporter.collectors();
                    const CollectorLink *offered = collectors.offered();
                    if (!offered)
                        return QString();
                    return Tr::tr("&Use %1 Until %2 Is Back")
                        .arg(shortened(offered->name()), shortened(collectors.main()->name()));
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

// The hooks, without a terminal. It opens by itself when nobody has chosen an account yet, as after
// the first install, and when the hooks have to be put right.
Tray::Command agents(Reporter &reporter, const AppPaths &paths)
{
    const TrayDialog dialog(
        [paths] { return std::make_unique<AgentsDialog>(paths, QDir::homePath()); });
    if (maySetUpSystem(paths)) {
        QTimer::singleShot(0, &reporter, [paths, dialog] {
            if (!agentFoldersNeedALook(paths, QDir::homePath()))
                return;
            startAgentFolders(paths); // asked once is enough
            dialog();
        });
    }
    return {.text = Tr::tr("Coding &Agents..."), .run = dialog};
}

} // namespace

Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths)
{
    return {.app = App::Reporter,
            .name = paths.titled(QStringLiteral("High Raven Reporter")),
            .look = [&reporter] { return reporterView(reporter.status()); },
            .openUi = [&reporter] { reporter.openUi(); },
            .commands = {useOffered(reporter), connectTo(reporter, paths), agents(reporter, paths)},
            .switches = {notifications(reporter), onlyInUse(reporter), autostart(reporter)},
            .stopText = Tr::tr("S&top Reporter"),
            .stop = [&reporter] { reporter.quitOnPurpose(); }};
}

} // namespace highraven
