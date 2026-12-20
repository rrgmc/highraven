#include "tray/ReporterTray.h"

#include "dialogs/ConnectDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/core/SystemChanges.h"
#include "reporter/AgentFolders.h"
#include "reporter/AgentSetup.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "reporter/TrackingPause.h"
#include "tray/ReporterSettingsDialog.h"
#include "tray/TrayDialog.h"

#include <QCoreApplication>
#include <QDir>
#include <QTimer>

namespace highraven
{

using namespace Qt::StringLiterals;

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

// Reporter itself goes on: what it already has is still sent.
Tray::Switch pause(const AppPaths &paths)
{
    return {.text = Tr::tr("&Pause tracking"),
            .state = [paths]() -> std::optional<bool> { return isTrackingPaused(paths); },
            .set =
                [paths](bool on) {
                    QString error;
                    setTrackingPaused(paths, on, &error);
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

// It opens by itself, at the hooks, when nobody has chosen an account yet, as after the first
// install, and when the hooks have to be put right.
Tray::Command settings(Reporter &reporter, const AppPaths &paths)
{
    const TrayDialog dialog([&reporter, paths] {
        return std::make_unique<ReporterSettingsDialog>(reporter, paths, QDir::homePath());
    });
    if (maySetUpSystem(paths)) {
        QTimer::singleShot(0, &reporter, [paths, dialog] {
            if (!agentFoldersNeedALook(paths, QDir::homePath()))
                return;
            startAgentFolders(paths); // asked once is enough
            if (auto *shown = qobject_cast<ReporterSettingsDialog *>(dialog()))
                shown->showPage(ReporterSettingsDialog::kAgentsPage);
        });
    }
    return {.text = Tr::tr("&Settings..."), .run = dialog};
}

} // namespace

Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths)
{
    return {
        .app = App::Reporter,
        .name = paths.titled(QStringLiteral("High Raven Reporter")),
        .look = [&reporter] { return reporterView(reporter.status()); },
        .openUi = [&reporter] { reporter.openUi(); },
        .commands = {useOffered(reporter), connectTo(reporter, paths), settings(reporter, paths)},
        .switches = {notifications(reporter), pause(paths)},
        .stopText = Tr::tr("S&top Reporter"),
        .stop = [&reporter] { reporter.quitOnPurpose(); }};
}

} // namespace highraven
