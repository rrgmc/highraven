#include "tray/ReporterTray.h"

#include "dialogs/ConnectDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorWatch.h"
#include "platform/core/SystemChanges.h"
#include "reporter/AgentFolders.h"
#include "reporter/AgentSetup.h"
#include "reporter/Reporter.h"
#include "reporter/TrackingPause.h"
#include "tray/OwnCollector.h"
#include "tray/ReporterSettingsDialog.h"
#include "tray/TrayDialog.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QDir>
#include <QMessageBox>
#include <QPushButton>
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

// docs/design.md, "Pairing a machine". With this computer's collector, it can be a secondary of the
// one it pairs with (docs/one-app.md, "Becoming a secondary").
Tray::Command connectTo(Reporter &reporter, const AppPaths &paths, OwnCollector *collector)
{
    return {.text = Tr::tr("&Connect to a Collector..."),
            .run = TrayDialog([&reporter, paths, collector] {
                auto dialog = std::make_unique<ConnectDialog>(paths);
                if (collector && collector->starter().state() != CollectorStarter::State::Service) {
                    dialog->offerSecondary({.wasUsed = collector->wasUsed(),
                                            .become = [collector](const KnownCollector &primary) {
                                                QString error;
                                                collector->becomeSecondary(
                                                    primary.name, primary.id.toString(), &error);
                                                return error;
                                            }});
                }
                QObject::connect(dialog.get(), &QDialog::accepted, &reporter,
                                 [&reporter] { reporter.collectors().lookNow(); });
                return dialog;
            })};
}

// docs/design.md, "Pairing a machine". Only where other computers can reach this one's collector.
Tray::Command pairMachine(const AppPaths &paths, const OwnCollector &collector)
{
    return {.text = {},
            .run = TrayDialog([paths]() -> std::unique_ptr<QDialog> {
                auto owner = PairMachineDialog::ownerOf(paths);
                return owner ? std::make_unique<PairMachineDialog>(std::move(owner)) : nullptr;
            }),
            .changingText = [&collector] {
                return collector.canPair() ? Tr::tr("&Pair a Machine...") : QString();
            }};
}

// docs/protocol.md, "Stepping down": a secondary asks to take the place of this computer's
// collector, and its user answers in the list of machines, as its owner.
Tray::Command stepDownQuestion(const AppPaths &paths, const OwnCollector &collector)
{
    return {.text = {},
            .run = TrayDialog([paths, &collector]() -> std::unique_ptr<QDialog> {
                std::unique_ptr<PinnedClient> owner = PairMachineDialog::ownerOf(paths);
                if (!owner)
                    return nullptr;
                auto dialog =
                    std::make_unique<MachinesDialog>(owner.get(), collector.name(), [paths] {
                        return PairMachineDialog::ownerOf(paths);
                    });
                owner.release()->setParent(dialog.get());
                return dialog;
            }),
            .changingText = [&collector] {
                const QString name = collector.stepDownQuestion();
                return name.isEmpty()
                           ? QString()
                           : Tr::tr("&Answer %1 About the Primary...").arg(shortened(name));
            }};
}

// It opens by itself, at the hooks, when nobody has chosen an account yet, as after the first
// install, and when the hooks have to be put right.
Tray::Command settings(Reporter &reporter, const AppPaths &paths, OwnCollector *collector)
{
    const TrayDialog dialog([&reporter, paths, collector] {
        return std::make_unique<ReporterSettingsDialog>(reporter, paths, QDir::homePath(),
                                                        collector);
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

// Stopping the app stops both. With computers that report to this one, it asks first.
std::function<void()> stop(Reporter &reporter, const OwnCollector *collector, const AppPaths &paths)
{
    const TrayDialog question([&reporter, collector, paths]() -> std::unique_ptr<QDialog> {
        const int others = collector ? collector->otherMachines().value_or(0) : 0;
        if (others <= 0 || collector->role() == CollectorRole::Off) {
            reporter.quitOnPurpose();
            return nullptr;
        }
        auto box = std::make_unique<QMessageBox>(
            QMessageBox::Question, paths.titled(Tr::tr("Stop High Raven Reporter")),
            Tr::tr("%n other computers report to the collector of this computer.", nullptr, others),
            QMessageBox::Cancel);
        box->setObjectName(u"confirmStop"_s);
        box->setTextFormat(Qt::PlainText);
        box->setInformativeText(
            Tr::tr("Stopped, it stops the collector too. Their events wait on them until it is "
                   "back."));
        QAbstractButton *yes = box->addButton(Tr::tr("Stop"), QMessageBox::DestructiveRole);
        box->setDefaultButton(QMessageBox::Cancel);
        QObject::connect(yes, &QAbstractButton::clicked, &reporter,
                         [&reporter] { reporter.quitOnPurpose(); });
        return box;
    });
    return [question] { question(); };
}

} // namespace

Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths, OwnCollector *collector)
{
    QList<Tray::Command> commands{useOffered(reporter), connectTo(reporter, paths, collector)};
    if (collector) {
        commands.append(stepDownQuestion(paths, *collector));
        commands.append(pairMachine(paths, *collector));
    }
    commands.append(settings(reporter, paths, collector));
    return {.app = App::Reporter,
            .name = paths.titled(QStringLiteral("High Raven Reporter")),
            .look =
                [&reporter, collector] {
                    const TrayView view = reporterView(reporter.status());
                    if (!collector)
                        return view;
                    collector->refresh(); // for the next time
                    return joinedView(view, collector->view());
                },
            .openUi = [&reporter] { reporter.openUi(); },
            .commands = commands,
            .switches = {pause(paths)},
            .stopText = Tr::tr("S&top Reporter"),
            .stop = stop(reporter, collector, paths),
            .changingStopText =
                [collector] {
                    return collector && collector->role() != CollectorRole::Off
                               ? Tr::tr("S&top Reporter and Collector")
                               : Tr::tr("S&top Reporter");
                }};
}

} // namespace highraven
