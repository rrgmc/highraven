#include "tray/WatcherTray.h"

#include "dialogs/ConnectDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "paired/CollectorMover.h"
#include "paired/CollectorWatch.h"
#include "platform/core/SystemChanges.h"
#include "tray/OwnCollector.h"
#include "tray/TrayDialog.h"
#include "tray/WatcherSettingsDialog.h"
#include "watcher/AgentFolders.h"
#include "watcher/AgentSetup.h"
#include "watcher/TrackingPause.h"
#include "watcher/Watcher.h"

#include <highraven/Version.h>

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
    Q_DECLARE_TR_FUNCTIONS(highraven::WatcherTray)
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

// Watcher itself goes on: what it already has is still sent.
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
Tray::Command useOffered(Watcher &watcher)
{
    return {.text = {},
            .run =
                [&watcher] {
                    CollectorWatch &collectors = watcher.collectors();
                    const CollectorLink *offered = collectors.offered();
                    QString error;
                    if (offered && !collectors.useInstead(offered->id(), &error))
                        qWarning("cannot use another collector: %s", qPrintable(error));
                },
            .changingText =
                [&watcher] {
                    const CollectorWatch &collectors = watcher.collectors();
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

    MoveQuestion(Watcher &watcher, const AppPaths &paths)
        : QObject(&watcher), m_watcher(watcher), m_paths(paths), m_dialog([this] { return make(); })
    {
        connect(&watcher.mover(), &CollectorMover::offersChanged, this, [this] {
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
        const QList<CollectorMover::Offer> offers = m_watcher.mover().offers();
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
            if (!m_watcher.mover().accept(fromId, toId, &error))
                qWarning("cannot move to another collector: %s", qPrintable(error));
        });
        return box;
    }

    Watcher &m_watcher;
    const AppPaths m_paths;
    QHash<QString, std::chrono::steady_clock::time_point> m_asked; // by the old one's key
    TrayDialog m_dialog;
};

// The question again, from the menu, while there is something to ask.
Tray::Command moveTo(Watcher &watcher, const AppPaths &paths)
{
    auto *question = new MoveQuestion(watcher, paths);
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
Tray::Command connectTo(Watcher &watcher, const AppPaths &paths, OwnCollector *collector)
{
    return {.text = Tr::tr("&Connect to a Collector..."),
            .run = TrayDialog([&watcher, paths, collector] {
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
                QObject::connect(dialog.get(), &QDialog::accepted, &watcher,
                                 [&watcher] { watcher.collectors().lookNow(); });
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
TrayDialog settings(Watcher &watcher, const AppPaths &paths, OwnCollector *collector)
{
    const TrayDialog dialog([&watcher, paths, collector] {
        return std::make_unique<WatcherSettingsDialog>(watcher, paths, QDir::homePath(), collector);
    });
    if (maySetUpSystem(paths)) {
        QTimer::singleShot(0, &watcher, [paths, dialog] {
            if (!agentFoldersNeedALook(paths, QDir::homePath()))
                return;
            startAgentFolders(paths); // asked once is enough
            if (auto *shown = qobject_cast<WatcherSettingsDialog *>(dialog()))
                shown->showPage(WatcherSettingsDialog::kAgentsPage);
        });
    }
    return dialog;
}

// Stopping the app stops both. With computers that report to this one, it asks first.
std::function<void()> stop(Watcher &watcher, const OwnCollector *collector, const AppPaths &paths)
{
    const TrayDialog question([&watcher, collector, paths]() -> std::unique_ptr<QDialog> {
        const int others = collector ? collector->otherMachines().value_or(0) : 0;
        if (others <= 0 || collector->role() == CollectorRole::Off) {
            watcher.quitOnPurpose();
            return nullptr;
        }
        auto box = std::make_unique<QMessageBox>(
            QMessageBox::Question, paths.titled(Tr::tr("Stop High Raven Collector")),
            Tr::tr("%n other computers report to the collector of this computer.", nullptr, others),
            QMessageBox::Cancel);
        box->setObjectName(u"confirmStop"_s);
        box->setTextFormat(Qt::PlainText);
        box->setInformativeText(Tr::tr("Their events wait on them until it is "
                                       "back."));
        QAbstractButton *yes = box->addButton(Tr::tr("Stop"), QMessageBox::DestructiveRole);
        box->setDefaultButton(QMessageBox::Cancel);
        QObject::connect(yes, &QAbstractButton::clicked, &watcher,
                         [&watcher] { watcher.quitOnPurpose(); });
        return box;
    });
    return [question] { question(); };
}

} // namespace

Tray::Program watcherTray(Watcher &watcher, const AppPaths &paths, OwnCollector *collector)
{
    QList<Tray::Command> commands{moveTo(watcher, paths), useOffered(watcher),
                                  connectTo(watcher, paths, collector)};
    if (collector) {
        commands.append(stepDownQuestion(paths, *collector));
        commands.append(pairMachine(paths, *collector));
    }
    const TrayDialog ofSettings = settings(watcher, paths, collector);
    commands.append({.text = Tr::tr("&Settings..."), .run = ofSettings});
    return {.app = App::Watcher,
            .name = paths.titled(QStringLiteral("High Raven Collector")),
            .look =
                [&watcher, collector] {
                    const TrayView view = watcherView(watcher.status());
                    if (!collector)
                        return view;
                    collector->refresh(); // for the next time
                    return joinedView(view, collector->view());
                },
            .openUi = [&watcher] { watcher.openUi(); },
            .commands = commands,
            .switches = {pause(paths)},
            .stopText = Tr::tr("S&top Collector"),
            .stop = stop(watcher, collector, paths),
            .version = QLatin1String(kVersion),
            .openSettings =
                [ofSettings](const QString &page) {
                    if (auto *shown = qobject_cast<WatcherSettingsDialog *>(ofSettings()))
                        shown->showPage(page);
                }};
}

} // namespace highraven
