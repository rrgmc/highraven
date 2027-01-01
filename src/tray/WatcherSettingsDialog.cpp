#include "tray/WatcherSettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/SettingsPage.h"
#include "mirante/look/PlainText.h"
#include "secure/LocalPairing.h"
#include "secure/ShownName.h"
#include "tray/AgentsDialog.h"
#include "tray/CollectorPages.h"
#include "tray/OwnCollector.h"
#include "watcher/Watcher.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardItemModel>
#include <QSysInfo>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

const QString WatcherSettingsDialog::kAgentsPage = u"agentsDialog"_s;
const QString WatcherSettingsDialog::kGeneralPage = u"general"_s;

namespace
{

// Minutes between two texts about a session, as offered. 0 is after every turn.
constexpr int kIntervals[] = {0, 5, 10, 15, 30, 60};

} // namespace

WatcherSettingsDialog::WatcherSettingsDialog(Watcher &watcher, const AppPaths &paths,
                                             const QString &home, OwnCollector *collector,
                                             QWidget *parent)
    : PagedDialog(parent),
      m_watcher(watcher),
      m_before(watcher.config()),
      m_collector(collector),
      m_paths(paths)
{
    setObjectName(u"collectorSettings"_s);
    setWindowTitle(paths.titled(tr("Collector Settings")));
    // It can have been edited by hand since Watcher started.
    QString error;
    if (const auto config = WatcherConfig::load(paths, error))
        m_before = *config;
    addHeading(tr("This computer"));
    SettingsPage *general = addGeneral();
    addDialog(new AgentsDialog(paths, home, this));
    addSummaries();
    if (m_collector)
        addCollector(*general, paths);
    addSent(*general);
    say(error);
}

void WatcherSettingsDialog::done(int result)
{
    // Closed while it waits for the yes: it asks no more. The primary still has the question.
    m_secondary.reset();
    // Nor whether the old primary steps down, whose question goes after a while.
    m_stepDown.reset();
    m_lastList.stop();
    if (m_role) {
        m_role->setEnabled(m_collector->roleError().isEmpty());
        m_primary->setEnabled(true);
    }
    PagedDialog::done(result);
}

bool WatcherSettingsDialog::isLoaded() const
{
    return !m_collectorPages || m_collectorPages->isLoaded();
}

// docs/one-app.md, "The icon and the settings".
void WatcherSettingsDialog::addCollector(SettingsPage &page, const AppPaths &paths)
{
    SettingsCard *card = page.addCard(
        tr("Role"), tr("One of your computers keeps the sessions of all of them, for the "
                       "dashboards: the primary. The others send theirs to it."));
    m_role = card->addChoice(u"role"_s, tr("This computer"));
    m_role->addItem(tr("Primary: keeps the sessions of my computers"), int(CollectorRole::Primary));
    m_role->addItem(tr("Sends only: to the collector of another computer"),
                    int(CollectorRole::Off));
    // Becoming one comes with the primary's yes, and the primary in its place with Make This the
    // Primary (docs/one-app.md, "Becoming a secondary").
    if (m_collector->role() != CollectorRole::Secondary) {
        m_role->addItem(tr("Secondary: copies the settings of another collector"),
                        int(CollectorRole::Secondary));
    } else {
        const QString primary = m_collector->primary();
        m_role->addItem(primary.isEmpty()
                            ? tr("Secondary: copies the settings of the primary")
                            : tr("Secondary: copies the settings of \"%1\"").arg(primary),
                        int(CollectorRole::Secondary));
        if (auto *items = qobject_cast<QStandardItemModel *>(m_role->model())) {
            QStandardItem *toPrimary = items->item(m_role->findData(int(CollectorRole::Primary)));
            toPrimary->setEnabled(false);
            toPrimary->setToolTip(tr("A secondary is not made the primary here."));
        }
    }
    m_role->setCurrentIndex(m_role->findData(int(m_collector->role())));
    m_role->setEnabled(m_collector->roleError().isEmpty());
    // docs/one-app.md, "When the primary is gone for good".
    m_roleCard = card;
    auto *makePrimaryRow = new QWidget(card);
    m_makePrimary = new QPushButton(tr("&Make This the Primary..."), makePrimaryRow);
    m_makePrimary->setObjectName(u"makePrimary"_s);
    m_makePrimary->setAutoDefault(false);
    m_makePrimary->setToolTip(tr("For when the primary is gone for good: this collector keeps what "
                                 "it has, and its settings are its own."));
    connect(m_makePrimary, &QPushButton::clicked, this, &WatcherSettingsDialog::askToMakePrimary);
    m_anyway = new QPushButton(tr("Make It the Primary &Anyway"), makePrimaryRow);
    m_anyway->setObjectName(u"makePrimaryAnyway"_s);
    m_anyway->setAutoDefault(false);
    m_anyway->hide();
    connect(m_anyway, &QPushButton::clicked, this, [this] {
        stopAsking();
        becomePrimary();
    });
    m_lastList.callOnTimeout(this, [this] {
        // As its stream to the old primary said "successors" (collector/MachinesCopy.h).
        const QJsonValue kept =
            m_collector->starter().status().value("copy"_L1)["machines"_L1]["revision"_L1];
        const bool hasIt = kept.toInteger(0) >= m_lastRevision;
        if (!hasIt && std::chrono::steady_clock::now() < m_lastListUntil) {
            m_collector->refresh();
            return;
        }
        if (!hasIt)
            qWarning("this computer's collector has not got the last list of machines of its old "
                     "primary, and is made the primary all the same");
        m_lastList.stop();
        becomePrimary();
    });
    auto *row = new QHBoxLayout(makePrimaryRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->addStretch(1);
    row->addWidget(m_anyway);
    row->addWidget(m_makePrimary);
    card->addRow(makePrimaryRow); // under the role
    m_primary = card->addChoice(u"primary"_s, tr("Copies from"));
    m_primary->setToolTip(tr("Only a primary is copied from, never a secondary."));
    m_primaryNote = card->addText(u"primaryNote"_s);
    card->setRowVisible(m_primary, false);
    card->setRowVisible(m_primaryNote, false);
    m_roleChange = card->addText(u"roleChange"_s);
    m_roleChange->setForegroundRole(QPalette::WindowText); // what OK does is not to be missed
    m_roleChange->hide();
    m_collectorState = card->addText(u"collectorState"_s);
    if (m_collector->role() == CollectorRole::Off && m_collector->wasUsed())
        card->addText(
            u"collectorData"_s,
            tr("A collector ran on this computer before. Its sessions and settings stay here, "
               "and so do the computers paired with it, for when it is Primary again."));
    connect(m_role, &QComboBox::currentIndexChanged, this, [this, card] {
        const bool toSecondary =
            CollectorRole(m_role->currentData().toInt()) == CollectorRole::Secondary &&
            m_collector->role() != CollectorRole::Secondary;
        if (toSecondary)
            listPrimaries();
        card->setRowVisible(m_primary, toSecondary);
        card->setRowVisible(m_primaryNote, toSecondary && !m_primaryNote->text().isEmpty());
        showRoleChange();
    });
    connect(m_primary, &QComboBox::currentIndexChanged, this,
            &WatcherSettingsDialog::showRoleChange);

    if (m_collector->role() != CollectorRole::Off && m_collector->roleError().isEmpty()) {
        QString name = m_collector->name();
        if (!isShownName(name))
            name = toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
        m_collectorPages = new CollectorPages(*this, page, *card, paths, name);
        connect(m_collectorPages, &CollectorPages::restartWanted, m_collector,
                &OwnCollector::restart);
    }
    connect(m_collector, &OwnCollector::changed, this, &WatcherSettingsDialog::showCollector);
    showCollector();
}

void WatcherSettingsDialog::showRoleChange()
{
    const auto wanted = CollectorRole(m_role->currentData().toInt());
    QString text;
    if (wanted == CollectorRole::Off) {
        text = tr("OK stops keeping the sessions here. Its data stays, and the computers "
                  "that report to it keep their events until it is back.");
    } else if (wanted == CollectorRole::Primary) {
        text = tr("OK starts keeping the sessions here. The settings for that are here then.");
    } else if (m_primary->currentIndex() >= 0) {
        // docs/one-app.md, "Becoming a secondary".
        const QString primary = dialogs::shortName(this, m_primary->currentData().toString());
        text = tr("OK asks \"%1\" to let this computer work as its secondary, and its owner says "
                  "yes there. This computer's collector then copies its settings, with the tokens "
                  "for GitHub and GitLab, and stands in for it here when it cannot be reached.")
                   .arg(primary);
        if (m_collector->wasUsed())
            text += u' ' + tr("The settings that this collector has now are replaced by those of "
                              "\"%1\": sessions keep their category where it has one of the same "
                              "name.")
                               .arg(primary);
    }
    m_roleChange->setText(text);
    m_roleChange->setVisible(wanted != m_collector->role() && !text.isEmpty());
    dialogs::fit(this);
}

// Asked once, when Secondary is first chosen, as each one is asked over the network.
void WatcherSettingsDialog::listPrimaries()
{
    if (!m_primaryAsks.empty() || m_primary->count() > 0)
        return;
    QString error;
    const auto list = PairedList(m_paths).load(&error);
    if (list) {
        for (const KnownCollector &one : list->collectors) {
            if (!one.isLocal && !one.uiToken.isEmpty())
                m_primaries.append(one);
        }
    }
    if (m_primaries.isEmpty()) {
        m_primaryNote->setText(
            !error.isEmpty()
                ? error
                : tr("This computer is paired with no other collector. Connect to the primary "
                     "first, with Connect to a Collector in the menu."));
        m_primary->setEnabled(false);
        return;
    }
    auto *items = qobject_cast<QStandardItemModel *>(m_primary->model());
    for (qsizetype i = 0; i < m_primaries.size(); ++i) {
        const KnownCollector &one = m_primaries.at(i);
        m_primary->addItem(one.name, one.name);
        auto ask = std::make_unique<CopiedFromAsk>(one);
        connect(ask.get(), &CopiedFromAsk::answered, this,
                [this, items, row = int(i)](CopiedFrom what, const QString &why) {
                    QStandardItem *item = items ? items->item(row) : nullptr;
                    if (!item)
                        return;
                    item->setToolTip(mirante::plainToolTip(why));
                    if (what == CopiedFrom::Primary || what == CopiedFrom::Silent)
                        return; // one that is silent may answer when it is asked
                    item->setEnabled(false);
                    if (m_primary->currentIndex() == row) {
                        // Another one, if there is one that can be.
                        for (int other = 0; other < m_primary->count(); ++other) {
                            if (items->item(other)->isEnabled()) {
                                m_primary->setCurrentIndex(other);
                                break;
                            }
                        }
                    }
                    showRoleChange();
                });
        m_primaryAsks.push_back(std::move(ask));
    }
}

// docs/one-app.md, "Becoming a secondary": the primary's owner says yes, which may take a while,
// and then it is one.
void WatcherSettingsDialog::becomeSecondary(const Done &done)
{
    const int row = m_primary->currentIndex();
    const auto *items = qobject_cast<QStandardItemModel *>(m_primary->model());
    if (row < 0 || row >= m_primaries.size() || (items && !items->item(row)->isEnabled())) {
        showPage(kGeneralPage);
        done(tr("Choose a primary to copy from."));
        return;
    }
    const auto end = [this, done](const QString &problem) {
        m_secondary.release()->deleteLater(); // it is the one that speaks
        m_role->setEnabled(true);
        m_primary->setEnabled(true);
        showRoleChange();
        done(problem);
    };
    m_role->setEnabled(false);
    m_primary->setEnabled(false);
    m_secondary =
        std::make_unique<SecondaryRequest>(m_paths, m_primaries.at(row), m_secondaryOptions);
    const QString name = dialogs::shortName(this, m_primaries.at(row).name);
    connect(m_secondary.get(), &SecondaryRequest::waiting, this, [this, name](const QString &why) {
        QString text = tr("Waiting for the yes of \"%1\". Its owner gives it there, in Paired "
                          "Machines.")
                           .arg(name);
        if (!why.isEmpty())
            text += u' ' + why;
        m_roleChange->setText(text);
        m_roleChange->show();
        dialogs::fit(this);
    });
    connect(m_secondary.get(), &SecondaryRequest::allowed, this,
            [this, end](const KnownCollector &primary) {
                QString error;
                m_collector->becomeSecondary(primary.name, primary.id.toString(), &error);
                end(error);
            });
    connect(m_secondary.get(), &SecondaryRequest::failed, this, end);
    showPage(kGeneralPage);
    m_roleChange->setText(tr("Asking \"%1\"...").arg(name));
    m_roleChange->show();
    m_secondary->start();
}

void WatcherSettingsDialog::showCollector()
{
    using State = CollectorStarter::State;
    const State state = m_collector->starter().state();
    m_roleCard->setRowVisible(m_makePrimary->parentWidget(),
                              m_collector->role() == CollectorRole::Secondary &&
                                  m_collector->roleError().isEmpty() && state != State::Service);
    if (!m_collector->roleError().isEmpty()) {
        m_collectorState->setText(m_collector->roleError());
        m_collectorState->show();
        return;
    }
    const QStringList lines = m_collector->view().lines;
    m_collectorState->setText(lines.join(u'\n'));
    m_collectorState->setVisible(!lines.isEmpty());
    // It answers now, and the one that was made the primary has started again.
    const bool isNew = std::exchange(m_collectorWas, int(state)) != int(state);
    if (!m_collectorPages || (state != State::Running && state != State::Found) ||
        m_collector->starter().isStopping())
        return;
    if (m_beforePrimary != 0) {
        if (m_collector->starter().processId() == m_beforePrimary)
            return;
        m_beforePrimary = 0;
        m_collectorPages->load();
    } else if (isNew) {
        m_collectorPages->load();
    }
}

// docs/one-app.md, "When the primary is gone for good": it says what happens, as nothing of it can
// be undone here.
void WatcherSettingsDialog::askToMakePrimary()
{
    const QString primary = m_collector->primary().isEmpty()
                                ? tr("the primary")
                                : u"\"%1\""_s.arg(dialogs::shortName(this, m_collector->primary()));
    auto *question = new QMessageBox(
        QMessageBox::Question, tr("Make This the Primary"),
        tr("Make this computer's collector the primary, in place of %1?").arg(primary),
        QMessageBox::Cancel, this);
    question->setObjectName(u"makePrimaryQuestion"_s);
    question->setAttribute(Qt::WA_DeleteOnClose);
    question->setTextFormat(Qt::PlainText);
    question->setInformativeText(
        tr("It stops copying from %1, and keeps what it has: the sessions, the settings, the "
           "categories, and the tokens for GitHub and GitLab, where it still has them. Its "
           "settings are its own from then "
           "on, and are changed here. It starts again for this, reached from the network as its "
           "settings say, and this computer's dashboard uses it as the main collector.\n\n"
           "This computer moves to it from %1 at once. While %1 answers, it is asked first, and "
           "its owner says yes there: it then becomes a secondary of this one, or is turned off, "
           "and tells the computers that report to it to move here. Each of the other computers "
           "that %1 told of this secondary asks its user once, when %1 says so or does not "
           "answer, whether to use it, and then moves without pairing again. One that does not "
           "answer now is told when it is back.\n\nDo this on one computer only, or each primary "
           "would have some of the computers.")
            .arg(primary));
    auto *yes = question->addButton(tr("Make It the Primary"), QMessageBox::AcceptRole);
    yes->setObjectName(u"makePrimaryYes"_s);
    question->setDefaultButton(QMessageBox::Cancel);
    connect(yes, &QAbstractButton::clicked, this, &WatcherSettingsDialog::makePrimary);
    question->open();
}

// docs/protocol.md, "Stepping down": the old primary's owner says yes while it answers, so that a
// secondary on a stolen laptop cannot push the computers away from a primary that works.
void WatcherSettingsDialog::makePrimary()
{
    QString error;
    const auto id = Fingerprint::fromString(m_collector->primaryId());
    const auto list = id ? PairedList(m_paths).load(&error) : std::nullopt;
    const KnownCollector *old = list ? list->find(*id) : nullptr;
    const auto own = LocalPairing::read(m_paths.dataFolder(App::Collector), &error);
    // One that took this computer's token back, or removed it, cannot be asked either.
    const bool isTakenBack =
        m_collector->starter().status().value("copy"_L1)["state"_L1] == "revoked"_L1;
    if (!old || old->collectorToken.isEmpty() || !own || isTakenBack) {
        // It cannot be asked, as when it is gone: it is told when it is back.
        becomePrimary();
        return;
    }
    const QString name = dialogs::shortName(this, old->name);
    const auto tell = [this](const QString &text) {
        m_roleChange->setText(text);
        m_roleChange->show();
        dialogs::fit(this);
    };
    m_makePrimary->setEnabled(false);
    m_role->setEnabled(false);
    m_stepDown = std::make_unique<PrimaryRequest>(*old, own->fingerprint, m_stepDownOptions.ask);
    connect(m_stepDown.get(), &PrimaryRequest::waiting, this, [this, tell, name] {
        m_anyway->hide();
        tell(tr("Waiting for the yes of \"%1\". Its owner answers there, in Paired Machines, "
                "whether it steps down for this one.")
                 .arg(name));
    });
    connect(m_stepDown.get(), &PrimaryRequest::silent, this, [this, tell, name](bool hasAnswered) {
        if (!hasAnswered) {
            // Gone, as far as anybody can tell here: as before, and it is told later.
            stopAsking();
            becomePrimary();
            return;
        }
        m_anyway->show();
        tell(tr("\"%1\" does not answer now. This computer's collector can be made the "
                "primary anyway: \"%1\" is told when it is back.")
                 .arg(name));
    });
    connect(m_stepDown.get(), &PrimaryRequest::refused, this, [this, tell, name] {
        stopAsking();
        tell(tr("The owner of \"%1\" said no: this computer's collector stays its secondary.")
                 .arg(name));
    });
    connect(m_stepDown.get(), &PrimaryRequest::steppedDownForAnother, this,
            [this, tell, name](const Successor &other) {
                stopAsking();
                tell(tr("\"%1\" has stepped down for \"%2\" already: this computer's collector "
                        "stays a secondary. Its computers move to \"%2\".")
                         .arg(name, dialogs::shortName(this, other.name)));
            });
    connect(m_stepDown.get(), &PrimaryRequest::failed, this, [this, tell](const QString &why) {
        stopAsking();
        m_makePrimary->setEnabled(false);
        m_anyway->show();
        tell(why + u' ' + tr("This computer's collector can be made the primary anyway."));
    });
    connect(m_stepDown.get(), &PrimaryRequest::steppedDown, this,
            [this, tell, name](qint64 revision) {
                stopAsking();
                m_makePrimary->setEnabled(false);
                tell(tr("\"%1\" has stepped down. Taking its last list of machines...").arg(name));
                awaitLastList(revision);
            });
    tell(tr("Asking \"%1\" to step down...").arg(name));
    m_stepDown->start();
}

void WatcherSettingsDialog::stopAsking()
{
    if (m_stepDown)
        m_stepDown.release()->deleteLater(); // it may be the one that speaks
    m_anyway->hide();
    m_makePrimary->setEnabled(true);
    m_role->setEnabled(m_collector->roleError().isEmpty());
}

void WatcherSettingsDialog::awaitLastList(qint64 revision)
{
    m_lastRevision = revision;
    m_lastListUntil = std::chrono::steady_clock::now() + m_stepDownOptions.lastList;
    m_collector->refresh();
    m_lastList.start(m_stepDownOptions.lookEvery);
}

void WatcherSettingsDialog::becomePrimary()
{
    const qint64 before = m_collector->starter().processId();
    QString error;
    if (!m_collector->becomePrimary(&error)) {
        say(error);
        return;
    }
    // Its pages say what the primary says, once it runs again.
    if (m_collectorPages) {
        m_collectorPages->forget();
        m_beforePrimary = before != 0 ? before : -1;
    }
    m_role->blockSignals(true);
    m_role->setItemText(m_role->findData(int(CollectorRole::Secondary)),
                        tr("Secondary: copies the settings of another collector"));
    if (auto *items = qobject_cast<QStandardItemModel *>(m_role->model())) {
        QStandardItem *toPrimary = items->item(m_role->findData(int(CollectorRole::Primary)));
        toPrimary->setEnabled(true);
        toPrimary->setToolTip({});
    }
    m_role->setCurrentIndex(m_role->findData(int(CollectorRole::Primary)));
    m_role->blockSignals(false);
    m_roleChange->setText(tr("This computer's collector is the primary now. It starts again for "
                             "it, and its settings can be changed here then."));
    m_roleChange->show();
    showCollector();
    dialogs::fit(this);
}

SettingsPage *WatcherSettingsDialog::addGeneral()
{
    SettingsPage *page = addPage(kGeneralPage, tr("General"));
    const Autostart *autostart = m_watcher.autostart();
    m_startedAtSignIn = autostart && autostart->state() == Autostart::State::On;
    SettingsCard *card = page->addCard();
    m_startAtSignIn = card->addSwitch(u"startAtSignIn"_s, tr("Start the collector when I sign in"),
                                      m_startedAtSignIn);
    m_startAtSignIn->setEnabled(autostart != nullptr);

    return page;
}

void WatcherSettingsDialog::addSent(SettingsPage &page)
{
    SettingsCard *sent = page.addCard(tr("Also show in the dashboards"));
    m_readUsage = sent->addSwitch(u"readUsage"_s, tr("How much of each account's plan is used"),
                                  m_before.usage.read);
    m_readUsage->setToolTip(
        tr("The collector asks Claude Code, Codex and Antigravity for it. It starts their own "
           "programs for a moment, and only for the accounts that are at work on this computer. "
           "It uses none of their allowance."));
    m_sendLoad = sent->addSwitch(u"sendLoad"_s, tr("CPU and memory use of this computer"),
                                 m_before.sendLoad);
    m_sendLoad->setToolTip(tr("Two percentages every 30 seconds, for the panel \"Computers\"."));
}

void WatcherSettingsDialog::addSummaries()
{
    const WatcherConfig::Summaries &summaries = m_before.summaries;
    SettingsPage *page = addPage(
        u"summaries"_s, tr("Summaries"),
        tr("Claude Code can write a line about each session for the dashboards. It reads the last "
           "prompts, the last reply and the list of tasks, and uses a little of the allowance of "
           "the session's account. Nothing shows in the session."));
    SettingsCard *card = page->addCard(tr("What it writes"));
    m_automatic =
        card->addSwitch(u"automatic"_s, tr("What a session is about"), summaries.automatic);
    m_automaticProgress =
        card->addSwitch(u"automaticProgress"_s, tr("How far it is, and the time left"),
                        m_before.progress.automatic);
    m_automaticProgress->setToolTip(
        tr("After a turn, and when the list of tasks changes. A session that was asked with "
           "/highraven-progress says it itself."));
    m_interval = card->addChoice(u"interval"_s, tr("How often, at most"));
    const auto offer = [this](int minutes) {
        m_interval->addItem(minutes == 0    ? tr("After every turn")
                            : minutes == 60 ? tr("Once an hour")
                                            : tr("Every %1 minutes").arg(minutes),
                            minutes);
    };
    for (const int minutes : kIntervals)
        offer(minutes);
    // config.json can have any other.
    const int wanted = int(summaries.interval.count());
    if (m_interval->findData(wanted) < 0)
        offer(wanted);
    m_interval->setCurrentIndex(m_interval->findData(wanted));
    const auto follow = [this] {
        m_interval->setEnabled(m_automatic->isChecked() || m_automaticProgress->isChecked());
    };
    connect(m_automatic, &QCheckBox::toggled, this, follow);
    connect(m_automaticProgress, &QCheckBox::toggled, this, follow);
    follow();

    SettingsCard *how = page->addMore(tr("Claude Code"));
    m_model = new QLineEdit(summaries.model, how);
    m_model->setObjectName(u"model"_s);
    m_model->setPlaceholderText(WatcherConfig::Summaries().model);
    how->addRow(tr("Model"), m_model);
    auto *program = new QWidget(how);
    program->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_claude = new QLineEdit(QDir::toNativeSeparators(summaries.claude), program);
    m_claude->setObjectName(u"claude"_s);
    m_claude->setPlaceholderText(tr("found by itself"));
    auto *browse = new QPushButton(tr("Browse..."), program);
    browse->setAutoDefault(false);
    connect(browse, &QPushButton::clicked, this, &WatcherSettingsDialog::chooseClaude);
    auto *row = new QHBoxLayout(program);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_claude, 1);
    row->addWidget(browse);
    how->addRow(tr("Program"), program);
    program->setFocusProxy(m_claude);
    page->addChange([this] {
        const QString model = m_model->text().trimmed();
        return !model.isEmpty() && model != WatcherConfig::Summaries().model;
    });
    page->addChange([this] { return !m_claude->text().trimmed().isEmpty(); });
    page->countChanges();
}

void WatcherSettingsDialog::chooseClaude()
{
    const QString file =
        QFileDialog::getOpenFileName(this, tr("Claude Code's Program"), m_claude->text());
    if (!file.isEmpty())
        m_claude->setText(QDir::toNativeSeparators(file));
}

WatcherConfig WatcherSettingsDialog::wanted() const
{
    WatcherConfig config = m_before;
    config.sendLoad = m_sendLoad->isChecked();
    config.summaries.automatic = m_automatic->isChecked();
    config.summaries.interval = std::chrono::minutes(m_interval->currentData().toInt());
    const QString model = m_model->text().trimmed();
    config.summaries.model = model.isEmpty() ? WatcherConfig::Summaries().model : model;
    config.progress.automatic = m_automaticProgress->isChecked();
    config.usage.read = m_readUsage->isChecked();
    const QString claude = m_claude->text().trimmed();
    config.summaries.claude =
        claude.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(claude));
    return config;
}

QString WatcherSettingsDialog::apply()
{
    const WatcherConfig config = wanted();
    const QString &claude = config.summaries.claude;
    if (claude != m_before.summaries.claude && !claude.isEmpty() &&
        !(QDir::isAbsolutePath(claude) && QFileInfo(claude).isFile())) {
        showField(m_claude);
        return tr("There is no program \"%1\".").arg(QDir::toNativeSeparators(claude));
    }
    QString error;
    if (config != m_before && !m_watcher.changeConfig(m_before, config, &error))
        return error;
    m_before = config; // another try writes it no second time

    if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
        if (!m_watcher.setAutostart(m_startAtSignIn->isChecked(), &error))
            return error;
        m_startedAtSignIn = m_startAtSignIn->isChecked();
    }
    return {};
}

void WatcherSettingsDialog::applyThen(const Done &done)
{
    if (const QString problem = apply(); !problem.isEmpty() || !m_collector) {
        done(problem);
        return;
    }
    const auto wanted = CollectorRole(m_role->currentData().toInt());
    if (m_role->isEnabled() && wanted == CollectorRole::Secondary &&
        wanted != m_collector->role()) {
        // Its own settings first, such as its name, which stay its own.
        if (!m_collectorPages || !m_collectorPages->isLoaded()) {
            becomeSecondary(done);
            return;
        }
        m_collectorPages->applyThen([this, done](const QString &problem) {
            if (problem.isEmpty())
                becomeSecondary(done);
            else
                done(problem);
        });
        return;
    }
    if (m_role->isEnabled() && wanted != m_collector->role()) {
        QString error;
        if (!m_collector->setRole(wanted, &error)) {
            showPage(kGeneralPage);
            done(error);
            return;
        }
        if (wanted == CollectorRole::Off) {
            done({});
            return;
        }
    }
    // Its settings are only for one that answers; the window says when it does not.
    if (!m_collectorPages || !m_collectorPages->isLoaded()) {
        done({});
        return;
    }
    m_collectorPages->applyThen(done);
}

} // namespace highraven
