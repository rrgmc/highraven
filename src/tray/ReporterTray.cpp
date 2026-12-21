#include "tray/ReporterTray.h"

#include "dialogs/ConnectDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorMover.h"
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
#include <QHash>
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

// docs/protocol.md, "A computer moving": the question, with the names of this computer's list,
// never those that the new primary gives itself.
class MoveQuestion : public QObject
{
public:
    // Asked by itself again only after this, while the old one stays silent, or at the next start.
    static constexpr auto kAskAgain = std::chrono::hours(24);

    MoveQuestion(Reporter &reporter, const AppPaths &paths)
        : QObject(&reporter),
          m_reporter(reporter),
          m_paths(paths),
          m_dialog([this] { return make(); })
    {
        connect(&reporter.mover(), &CollectorMover::offersChanged, this, [this] {
            const auto offer = first();
            if (!offer)
                return;
            const QString from = offer->claim.from.toString();
            const auto asked = m_asked.constFind(from);
            if (asked != m_asked.cend() && std::chrono::steady_clock::now() - *asked < kAskAgain)
                return;
            m_asked.insert(from, std::chrono::steady_clock::now());
            m_dialog();
        });
    }

    std::optional<CollectorMover::Offer> first() const
    {
        const QList<CollectorMover::Offer> offers = m_reporter.mover().offers();
        return offers.isEmpty() ? std::nullopt : std::optional(offers.first());
    }
    void ask() { m_dialog(); }

private:
    std::unique_ptr<QDialog> make()
    {
        const auto offer = first();
        if (!offer)
            return nullptr;
        const QString from = offer->claim.fromName;
        const QString to = offer->claim.to.name;
        auto box = std::make_unique<QMessageBox>(
            QMessageBox::Question, m_paths.titled(Tr::tr("A New Primary")),
            Tr::tr("%1 is the new primary, in place of %2. Use it from now on?").arg(to, from),
            QMessageBox::NoButton);
        box->setObjectName(u"moveQuestion"_s);
        box->setTextFormat(Qt::PlainText);
        QString more =
            Tr::tr("%2 does not answer, and it named %1 as a collector that may take its "
                   "place. With the yes, this computer shows its tokens for %2 to %1 "
                   "alone, gets new ones there without pairing again, and sends %1 "
                   "what waited for %2.")
                .arg(to, from);
        for (const CollectorMover::Claim &other : offer->others) {
            more += u"\n\n"_s + Tr::tr("%1 says that it took the place of %2 too, but later. Turn "
                                       "one of them off.")
                                    .arg(other.to.name, from);
        }
        box->setInformativeText(more);
        QAbstractButton *yes =
            box->addButton(Tr::tr("Use %1").arg(shortened(to)), QMessageBox::AcceptRole);
        yes->setObjectName(u"moveYes"_s);
        box->addButton(Tr::tr("Not Now"), QMessageBox::RejectRole)->setObjectName(u"moveNotNow"_s);
        box->setDefaultButton(qobject_cast<QPushButton *>(yes));
        const Fingerprint fromId = offer->claim.from;
        const Fingerprint toId = offer->claim.to.id;
        QObject::connect(yes, &QAbstractButton::clicked, this, [this, fromId, toId] {
            QString error;
            if (!m_reporter.mover().accept(fromId, toId, &error))
                qWarning("cannot move to another collector: %s", qPrintable(error));
        });
        return box;
    }

    Reporter &m_reporter;
    const AppPaths m_paths;
    QHash<QString, std::chrono::steady_clock::time_point> m_asked; // by the old one's key
    TrayDialog m_dialog;
};

// The question again, from the menu, while there is something to ask.
Tray::Command moveTo(Reporter &reporter, const AppPaths &paths)
{
    auto *question = new MoveQuestion(reporter, paths);
    return {.text = {},
            .run = [question] { question->ask(); },
            .changingText =
                [question] {
                    const auto offer = question->first();
                    if (!offer)
                        return QString();
                    return Tr::tr("&Use %1 in Place of %2...")
                        .arg(shortened(offer->claim.to.name), shortened(offer->claim.fromName));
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
    QList<Tray::Command> commands{moveTo(reporter, paths), useOffered(reporter),
                                  connectTo(reporter, paths, collector)};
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
