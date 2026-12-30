#include "tray/CollectorPages.h"

#include "dialogs/CategoriesDialog.h"
#include "dialogs/DialogParts.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "dialogs/SettingsPage.h"
#include "secure/ShownName.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QHostAddress>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSpinBox>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr int kBoth = 3;                  // both switches of a pair
const QString kOnlyHere = u"127.0.0.1"_s; // what CollectorConfig makes of "localhost"

// Where a token for ntfy goes.
bool isSameServer(const NtfyAddress &a, const NtfyAddress &b)
{
    return a.server.scheme() == b.server.scheme() && a.server.host() == b.server.host() &&
           a.server.port() == b.server.port();
}

} // namespace

CollectorPages::CollectorPages(PagedDialog &window, SettingsPage &own, SettingsCard &card,
                               const AppPaths &paths, const QString &name)
    : QObject(&window), m_window(window), m_paths(paths), m_owner(PairMachineDialog::ownerOf(paths))
{
    addOwn(own, card);
    m_window.addHeading(tr("All computers"));
    addLists(name);
    addNotifications();
    addLimits();
    for (QWidget *form : std::as_const(m_forms))
        form->setEnabled(false);
    for (QLabel *copied : std::as_const(m_copied))
        copied->hide();
    m_ntfyUnused->hide();
    load();
}

CollectorPages::~CollectorPages()
{
    if (m_owner)
        m_owner->stopTelling(this);
}

void CollectorPages::addOwn(SettingsPage &page, SettingsCard &card)
{
    m_name = new QLineEdit(&card);
    m_name->setObjectName(u"name"_s);
    m_name->setMaxLength(64);
    m_name->setToolTip(tr("What people see for this collector when they pair a machine."));
    card.addRow(tr("Name"), m_name);

    // A secondary's switch (docs/one-app.md, "A secondary for other computers").
    m_others = card.addSwitch(u"otherComputers"_s, tr("Let other computers report to this one"));
    m_others->setToolTip(
        tr("They pair with this collector as with any, with the number, and are not those of the "
           "primary. Turned off, they stay paired, and their events wait until it is on again."));
    m_others->hide();
    // A secondary's copying, with what went wrong (docs/one-app.md, "Copying").
    m_copyState = card.addText(u"copyState"_s);
    m_copyState->hide();
    m_restart = page.addText(
        u"restart"_s,
        tr("The collector restarts for this, which takes a moment. The machines stay paired, and "
           "keep their events until it is back."));
    m_restart->hide();

    SettingsCard *network = page.addMore(tr("Network"));
    m_listen = network->addChoice(u"listen"_s, tr("Reached from"));
    m_listen->addItem(tr("Every network of this computer"), QString());
    m_listen->addItem(tr("Only programs of this computer"), kOnlyHere);
    const QList<QHostAddress> all = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : all) {
        if (!address.isLoopback() && !address.isLinkLocal())
            m_listen->addItem(tr("Only %1").arg(address.toString()), address.toString());
    }
    m_listenHere = network->addText(
        u"listenHere"_s,
        tr("A secondary is reached from this computer only, until other computers may report "
           "to it."));
    m_listenHere->hide();
    m_port = new QSpinBox(network);
    m_port->setObjectName(u"port"_s);
    m_port->setRange(0, 65535);
    m_port->setSpecialValueText(tr("any free one"));
    network->addRow(tr("Port"), m_port);
    const QString standardListen = m_paths.isTest() ? kOnlyHere : QString();
    const quint16 standardPort = m_paths.ports().collector;
    page.addChange([this, standardListen] {
        return isLoaded() && m_listen->currentData().toString() != standardListen;
    });
    page.addChange([this, standardPort] { return isLoaded() && m_port->value() != standardPort; });

    connect(m_name, &QLineEdit::textChanged, this, &CollectorPages::update);
    connect(m_listen, &QComboBox::currentIndexChanged, this, &CollectorPages::update);
    connect(m_port, &QSpinBox::valueChanged, this, &CollectorPages::update);
    connect(m_others, &QCheckBox::toggled, this, [this] {
        showReach();
        update();
    });
    m_forms << m_name << m_others << m_listen << m_port;
    m_pages << &page;
}

// These speak to the collector by themselves, with a token of its owner each.
void CollectorPages::addLists(const QString &name)
{
    const auto add = [this](const auto &make) {
        std::unique_ptr<PinnedClient> owner = PairMachineDialog::ownerOf(m_paths);
        if (!owner)
            return;
        QDialog *page = make(owner.get());
        owner.release()->setParent(page);
        m_window.addDialog(page);
    };
    add([this, &name](PinnedClient *owner) {
        return new MachinesDialog(
            owner, name, [paths = m_paths] { return PairMachineDialog::ownerOf(paths); },
            &m_window);
    });
    add([this, &name](PinnedClient *owner) {
        return new CategoriesDialog(owner, m_paths, name, &m_window);
    });
    add([this, &name](PinnedClient *owner) {
        return new ForgeTokensDialog(owner, name, &m_window);
    });
}

void CollectorPages::addNotifications()
{
    SettingsPage *page =
        m_window.addPage(u"notifications"_s, tr("Notifications"),
                         tr("What you are told of. Whether a computer shows it at all is set in "
                            "the settings of High Raven there."));
    m_copied << page->addText(u"copiedNotifications"_s);

    // One field for two switches, whose four states are not all of use.
    const auto addPair = [this](SettingsCard *card, const QString &name, const QString &text,
                                bool NoticeRules::*first, bool NoticeRules::*second,
                                const QStringList &texts, int rare = -1) {
        QComboBox *box = card->addChoice(name, text);
        m_pairs.append({box, first, second, texts, rare});
        return box;
    };
    const auto addKind = [this](SettingsCard *card, const QString &name, const QString &text,
                                bool NoticeRules::*value) {
        QCheckBox *box = card->addSwitch(name, text);
        m_kinds.append({box, value});
        return box;
    };
    SettingsCard *sessions = page->addCard(tr("Sessions"));
    const QString never = tr("Do not tell me");
    QComboBox *needs = addPair(sessions, u"needsInput"_s, tr("Needs input"),
                               &NoticeRules::needsInput, &NoticeRules::mayNeedInput,
                               {never, tr("When it says so"), {}, tr("Also when it may need it")});
    needs->setToolTip(tr("Some agents do not say when they wait. High Raven then guesses it from "
                         "their silence."));
    addKind(sessions, u"error"_s, tr("A turn ended with an error"), &NoticeRules::error);
    addKind(sessions, u"stuck"_s, tr("Possibly stuck"), &NoticeRules::stuck);

    SettingsCard *pulls = page->addCard(tr("Pull requests"));
    addPair(pulls, u"blocked"_s, tr("Blocked"), &NoticeRules::prBlocked, &NoticeRules::ciFailed,
            {never, tr("Once the session stops"), tr("Only failed checks, at once"),
             tr("Also failed checks, at once")},
            2)
        ->setToolTip(tr("A check failed, it has a conflict, or changes were requested."));
    addKind(pulls, u"readyToMerge"_s, tr("Ready to merge"), &NoticeRules::readyToMerge);
    addPair(pulls, u"merged"_s, tr("Merged"), &NoticeRules::allMerged, &NoticeRules::prMerged,
            {never, tr("When all of a session are"), tr("Each one"),
             tr("Each one, and all of a session")},
            kBoth)
        ->setToolTip(tr("All of a session: once nothing of it is left open and it has stopped."));
    addKind(pulls, u"notLanded"_s, tr("Work was left on a branch without one"),
            &NoticeRules::notLanded)
        ->setToolTip(tr("Half an hour after the session stopped."));

    SettingsCard *pushes = page->addCard(tr("Tags and pushes"));
    addKind(pushes, u"tagPassed"_s, tr("All checks of a tag passed"), &NoticeRules::tagPassed)
        ->setToolTip(tr("Of the last tag that the session pushed, such as a release."));
    addKind(pushes, u"pushed"_s, tr("Work was pushed to the default branch"), &NoticeRules::pushed)
        ->setToolTip(tr("Without a pull request, once the session has stopped."));

    const NoticeRules standard;
    const auto addTime = [&](SettingsCard *card, const QString &name, const QString &text) {
        auto *field = new DurationField(tr("at once"), card);
        field->setObjectName(name);
        card->addRow(text, field);
        return field;
    };
    SettingsCard *phones = page->addCard(tr("Phones and ntfy"));
    m_phones = phones->addChoice(u"phones"_s, tr("Send it there"));
    m_phones->addItems({tr("Always"), tr("Only when I am away")});
    m_awayAfter = addTime(phones, u"awayAfter"_s, tr("Away when no computer is used for"));

    SettingsCard *delays = page->addMore(tr("How soon"));
    m_after = addTime(delays, u"after"_s, tr("A session that waits for you"));
    m_after->setToolTip(tr("While it is stopped until you answer."));
    m_canWaitAfter = addTime(delays, u"canWaitAfter"_s, tr("When the answer can wait"));
    m_canWaitAfter->setToolTip(
        tr("For a question that nothing stops for. Never sooner than the time above."));
    m_guessAfter = addTime(delays, u"guessAfter"_s, tr("One that may wait for you"));
    SettingsCard *where = page->addMore(tr("Where"));
    m_computers = where->addChoice(u"computers"_s, tr("Show it on"));
    m_computers->addItems({tr("The computer I use"), tr("Every computer")});
    SettingsCard *ntfy = page->addMore(tr("ntfy"), tr("A service that sends notifications to a "
                                                      "phone, also without High Raven's app."));
    m_ntfy = new QLineEdit(ntfy);
    m_ntfy->setObjectName(u"ntfy"_s);
    m_ntfy->setPlaceholderText(u"https://ntfy.example/topic"_s);
    m_ntfy->setToolTip(tr("The address of an ntfy topic, for a phone. Empty sends nothing there."));
    ntfy->addRow(tr("Address"), m_ntfy);
    m_ntfyToken = new QLineEdit(ntfy);
    m_ntfyToken->setObjectName(u"ntfyToken"_s);
    m_ntfyToken->setEchoMode(QLineEdit::Password);
    ntfy->addRow(tr("Token"), m_ntfyToken);
    m_ntfyUnused = ntfy->addText(
        u"ntfyUnused"_s,
        tr("Only the primary sends to ntfy, or both would. This one keeps its address, for when it "
           "is the primary."));

    page->addChange([this, standard] { return m_after->value() != standard.after; });
    page->addChange([this, standard] { return m_canWaitAfter->value() != standard.canWaitAfter; });
    page->addChange(
        [this, standard] { return m_guessAfter->value() != standard.mayNeedInputAfter; });
    page->addChange([this] { return m_computers->currentIndex() != 0; });
    page->addChange([this] { return !m_ntfy->text().isEmpty(); });

    m_follow = [this, needs, phones] {
        m_guessAfter->setEnabled(needs->currentData().toInt() == kBoth);
        // The computers say when they were used only when one of them is chosen.
        const bool canTell = m_computers->currentIndex() == 0;
        if (!canTell)
            m_phones->setCurrentIndex(0);
        m_phones->setEnabled(canTell);
        m_phones->setToolTip(
            canTell ? tr("The phones and tablets paired with this collector, and ntfy.")
                    : tr("\"Only when I am away\" needs \"The computer I use\" under More "
                         "options: else no computer says when it was used."));
        m_awayAfter->setEnabled(m_phones->currentIndex() == 1);
        phones->setRowVisible(m_awayAfter, m_phones->currentIndex() == 1);
    };
    connect(needs, &QComboBox::currentIndexChanged, this, m_follow);
    connect(m_computers, &QComboBox::currentIndexChanged, this, m_follow);
    connect(m_phones, &QComboBox::currentIndexChanged, this, m_follow);
    m_follow();
    m_forms.append(page);
    m_pages << page;
}

int CollectorPages::Pair::of(const NoticeRules &notices) const
{
    const int value = (notices.*first ? 1 : 0) + (notices.*second ? 2 : 0);
    // Told of nothing, whatever it says of the guess.
    return texts.at(value).isEmpty() ? 0 : value;
}

void CollectorPages::showPair(const Pair &pair, int value)
{
    pair.box->clear();
    for (int i = 0; i < pair.texts.size(); ++i) {
        if (!pair.texts.at(i).isEmpty() && (i != pair.rare || i == value))
            pair.box->addItem(pair.texts.at(i), i);
    }
    pair.box->setCurrentIndex(pair.box->findData(value));
}

void CollectorPages::addLimits()
{
    SettingsPage *page = m_window.addPage(u"limits"_s, tr("Time Limits"));
    m_copied << page->addText(u"copiedLimits"_s);
    const QString never = tr("never");
    const auto add = [&](SettingsCard *card, const QString &name, const QString &text,
                         const QString &whenNone, Rules::Duration Rules::*value,
                         const QString &more = {}) {
        auto *field = new DurationField(whenNone, card);
        field->setObjectName(name);
        field->setToolTip(more);
        card->addRow(text, field);
        m_limits.append({field, value});
        return field;
    };
    SettingsCard *needs = page->addCard(tr("When something needs you"));
    add(needs, u"stuckLimit"_s, tr("A working session is possibly stuck after"), never,
        &Rules::stuck);
    add(needs, u"prAfterWork"_s, tr("A pull request, once its session stopped, after"),
        tr("at once"), &Rules::prAfterWork,
        tr("While a session works, a pull request of it that is blocked or ready to merge shows "
           "beside it, as the session may still see to it. It needs you this long after the "
           "session stops."));
    add(needs, u"newBadge"_s, tr("The badge \"New\" goes away after"), never, &Rules::newBadge,
        tr("It goes away sooner when you open the session or prompt it."));
    SettingsCard *old = page->addCard(
        tr("Old sessions"), tr("A hidden session is out of the lists, and can be shown again. One "
                               "that is deleted is gone for good."));
    add(old, u"archiveEnded"_s, tr("Hide an ended session after"), never, &Rules::archiveEnded);
    add(old, u"archiveIdle"_s, tr("Hide any silent session after"), never, &Rules::archiveIdle);
    add(old, u"keepSessions"_s, tr("Delete a hidden session after"), never, &Rules::keepSessions,
        tr("Counted from its last event. A session that is on hold, muted, ongoing or a favorite "
           "stays. None is deleted before its events are, so none is while events are kept for "
           "ever."));

    const qsizetype first = m_limits.size();
    SettingsCard *guesses = page->addMore(tr("What silence means"));
    add(guesses, u"backgroundStuck"_s, tr("Work in the background is possibly stuck after"), never,
        &Rules::backgroundStuck,
        tr("With subagents. One that has only left a command or a server running counts as "
           "idle after it."));
    add(guesses, u"silentTool"_s, tr("A silent tool may wait for you after"), never,
        &Rules::silentTool, tr("For agents that do not say when they wait."));
    add(guesses, u"subagentQuiet"_s, tr("A silent subagent has ended after"), never,
        &Rules::subagentQuiet);
    add(guesses, u"ciWait"_s, tr("Stop waiting for checks after"), never, &Rules::ciWait);
    add(guesses, u"stale"_s, tr("A silent session is stale after"), never, &Rules::stale);
    SettingsCard *events = page->addMore(tr("Events"), tr("What the sessions did, for the panels "
                                                          "Activity and Hours. Older ones are "
                                                          "deleted for good."));
    add(events, u"keepEvents"_s, tr("Keep events for"), tr("ever"), &Rules::keepEvents,
        tr("More than 30 days: a machine can still send what it kept for so long."));
    for (const Limit &limit : std::as_const(m_limits).sliced(first)) {
        page->addChange([limit] { return limit.field->value() != Rules().*(limit.value); });
    }
    m_forms.append(page);
    m_pages << page;
}

void CollectorPages::ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
                         const Then &then)
{
    if (!m_owner)
        m_owner = PairMachineDialog::ownerOf(m_paths); // it may have started since
    if (!m_owner) {
        then({}, tr("The collector of this computer does not run."));
        return;
    }
    connect(m_owner->send(method, path, body, 10s), &PinnedReply::finished, this,
            [then](const PinnedAnswer &answer) {
                QString problem;
                if (answer.result != PinnedAnswer::Result::Answered)
                    problem = tr("The collector does not answer.");
                else if (answer.status >= 300)
                    problem = answer.json()
                                  .value_or(QJsonObject())
                                  .value("message"_L1)
                                  .toString(tr("The collector refused it."));
                then(answer, problem);
            });
}

void CollectorPages::say(const QString &problem)
{
    m_said = problem;
    m_window.say(problem);
}

void CollectorPages::forget()
{
    m_shared.reset();
    m_own.reset();
    ++m_generation; // what is on its way is of before
    m_loading = 0;
    // It may come back on another port, as with "any free one".
    if (m_owner) {
        m_owner->stopTelling(this);
        m_owner.reset();
    }
    for (QWidget *form : std::as_const(m_forms))
        form->setEnabled(false);
}

void CollectorPages::load()
{
    if (isLoaded() || m_loading > 0)
        return;
    m_loading = 2;
    const int generation = m_generation;
    ask("GET", "/settings", {},
        [this, generation](const PinnedAnswer &answer, const QString &problem) {
            if (generation != m_generation)
                return;
            --m_loading;
            QString error = problem;
            if (error.isEmpty()) {
                m_shared = SharedSettings::fromJson(answer.json().value_or(QJsonObject()), error);
                if (!m_shared)
                    error = tr("The collector's settings are not as expected: %1").arg(error);
            }
            if (!error.isEmpty())
                say(error);
            showSettings();
        });
    ask("GET", "/settings/own", {},
        [this, generation](const PinnedAnswer &answer, const QString &problem) {
            if (generation != m_generation)
                return;
            --m_loading;
            if (problem.isEmpty())
                m_own = OwnSettings::fromJson(answer.json().value_or(QJsonObject()));
            else
                say(problem);
            showSettings();
        });
}

void CollectorPages::showSettings()
{
    if (!isLoaded())
        return;
    if (!m_said.isEmpty())
        say({}); // from a try before this one
    m_name->setText(m_own->name);
    if (m_listen->findData(m_own->listen) < 0)
        m_listen->addItem(tr("Only %1").arg(m_own->listen), m_own->listen);
    m_listen->setCurrentIndex(m_listen->findData(m_own->listen));
    m_port->setValue(m_own->port);
    m_others->setChecked(m_own->otherComputers);

    const NoticeRules &notices = m_shared->notices;
    for (const Kind &kind : std::as_const(m_kinds))
        kind.box->setChecked(notices.*(kind.value));
    for (const Pair &pair : std::as_const(m_pairs))
        showPair(pair, pair.of(notices));
    m_after->setValue(notices.after);
    m_canWaitAfter->setValue(notices.canWaitAfter);
    m_guessAfter->setValue(notices.mayNeedInputAfter);
    m_computers->setCurrentIndex(notices.computers == NoticeRules::Computers::All ? 1 : 0);
    m_phones->setCurrentIndex(notices.phones == NoticeRules::Phones::Away ? 1 : 0);
    m_awayAfter->setValue(notices.awayAfter);
    m_ntfy->setText(m_shared->ntfy.address());
    m_ntfyToken->clear();
    m_ntfyToken->setModified(false);
    if (m_shared->hasNtfyToken) {
        m_ntfyToken->setPlaceholderText(tr("the one there is, kept"));
        m_ntfyToken->setToolTip(tr("Kept while the address stays on the same server."));
    } else {
        m_ntfyToken->setPlaceholderText(tr("only when the topic needs one"));
        m_ntfyToken->setToolTip({});
    }
    for (const Limit &limit : std::as_const(m_limits))
        limit.field->setValue(m_shared->rules.*(limit.value));

    for (QWidget *form : std::as_const(m_forms))
        form->setEnabled(true);
    showCopied();
    update();
    for (SettingsPage *page : std::as_const(m_pages))
        page->countChanges();
    emit loaded();
}

// docs/one-app.md, "What is copied": the secondary refuses every change of it, and ntfy is its own.
void CollectorPages::showCopied()
{
    const bool isCopy = m_shared->isSecondary();
    // Their own again on one that was made the primary.
    for (const Kind &kind : std::as_const(m_kinds))
        kind.box->setEnabled(!isCopy);
    for (const Pair &pair : std::as_const(m_pairs))
        pair.box->setEnabled(!isCopy);
    const QList<QWidget *> fields{m_after,     m_canWaitAfter, m_guessAfter,
                                  m_computers, m_phones,       m_awayAfter};
    for (QWidget *field : fields)
        field->setEnabled(!isCopy);
    for (const Limit &limit : std::as_const(m_limits))
        limit.field->setEnabled(!isCopy);
    if (!isCopy)
        m_follow(); // what goes by the boxes above
    const QString primary = m_shared->primary ? m_shared->primary->name : QString();
    QString text = tr("Copied from the primary, \"%1\": change these there.").arg(primary);
    text += u' ';
    text += isSet(m_shared->copiedAt)
                ? tr("Last copied %1.")
                      .arg(QLocale().toString(
                          QDateTime::fromStdTimePoint(m_shared->copiedAt).toLocalTime(),
                          QLocale::ShortFormat))
                : tr("Not copied yet.");
    for (QLabel *copied : std::as_const(m_copied)) {
        copied->setText(text);
        copied->setVisible(isCopy);
    }
    m_ntfyUnused->setVisible(isCopy);
    m_copyState->setText(copyText());
    m_copyState->setVisible(isCopy);
    showReach();
}

// Where a secondary is reached from goes by its switch. The role is the one that config.json says,
// as the switch is kept for a secondary alone.
void CollectorPages::showReach()
{
    const bool isSecondary = m_own && m_own->role == "secondary"_L1;
    const bool isHereOnly = isSecondary && !m_others->isChecked();
    m_others->setVisible(isSecondary);
    m_listen->setEnabled(isLoaded() && !isHereOnly);
    m_listenHere->setVisible(isHereOnly);
}

QString CollectorPages::copyText() const
{
    const QString primary = m_shared->primary ? m_shared->primary->name : QString();
    const SharedSettings::Copy copy = m_shared->copy.value_or(SharedSettings::Copy());
    QString text;
    if (copy.state == "copied"_L1)
        text = tr("Copies its settings from the primary, \"%1\", which it reaches.").arg(primary);
    else if (copy.state == "revoked"_L1)
        // docs/one-app.md, "Becoming a secondary": taken back or removed, it keeps the rest.
        return tr("%1. It copies no more, and keeps the rest as it was copied last, which cannot "
                  "be changed while this is a secondary. Turn this computer's collector Off, or "
                  "Make This the Primary.")
            .arg(copy.error.isEmpty() ? tr("\"%1\" took this collector back").arg(primary)
                                      : copy.error.first(1).toUpper() + copy.error.sliced(1));
    else if (copy.state == "waiting"_L1 || copy.state.isEmpty())
        text = tr("Copies its settings from the primary, \"%1\", which it does not reach now: it "
                  "goes on with the last copy until then.")
                   .arg(primary);
    else
        text = tr("Copies its settings from the primary, \"%1\", but: %2").arg(primary, copy.error);
    text += u' ';
    text += isSet(m_shared->copiedAt)
                ? tr("Last copied %1.")
                      .arg(QLocale().toString(
                          QDateTime::fromStdTimePoint(m_shared->copiedAt).toLocalTime(),
                          QLocale::ShortFormat))
                : tr("Not copied yet.");
    return text;
}

// Only what differs from what the collector said, so that what others change meanwhile stays.
QJsonObject CollectorPages::sharedChanges() const
{
    QJsonObject changes;
    // A secondary refuses them, whatever they are.
    const bool isCopy = m_shared->isSecondary();
    Rules rules = m_shared->rules;
    for (const Limit &limit : m_limits)
        rules.*(limit.value) = limit.field->value();
    QJsonObject rulesChanged;
    rules.writeChanges(m_shared->rules, rulesChanged);
    if (!rulesChanged.isEmpty() && !isCopy)
        changes.insert("rules"_L1, rulesChanged);

    NoticeRules notices = m_shared->notices;
    for (const Kind &kind : m_kinds)
        notices.*(kind.value) = kind.box->isChecked();
    for (const Pair &pair : m_pairs) {
        // One that stays as the collector has it keeps both of its switches.
        const int value = pair.box->currentData().toInt();
        if (value == pair.of(m_shared->notices))
            continue;
        notices.*(pair.first) = (value & 1) != 0;
        notices.*(pair.second) = (value & 2) != 0;
    }
    notices.after = m_after->value();
    notices.canWaitAfter = m_canWaitAfter->value();
    notices.mayNeedInputAfter = m_guessAfter->value();
    notices.computers = m_computers->currentIndex() == 1 ? NoticeRules::Computers::All
                                                         : NoticeRules::Computers::InUse;
    notices.phones =
        m_phones->currentIndex() == 1 ? NoticeRules::Phones::Away : NoticeRules::Phones::Always;
    notices.awayAfter = m_awayAfter->value();
    QJsonObject noticesChanged;
    notices.writeChanges(m_shared->notices, noticesChanged);
    if (!noticesChanged.isEmpty() && !isCopy)
        changes.insert("notify"_L1, noticesChanged);

    QJsonObject ntfy;
    const QString address = m_ntfy->text().trimmed();
    if (address != m_shared->ntfy.address())
        ntfy.insert("address"_L1, address);
    if (m_ntfyToken->isModified()) {
        ntfy.insert("token"_L1, m_ntfyToken->text());
    } else if (m_shared->hasNtfyToken && !address.isEmpty()) {
        // Another server gets no token that was meant for the last one.
        QString error;
        const auto wanted = NtfyAddress::fromJson(QJsonObject{{"address"_L1, address}}, error);
        if (wanted && !isSameServer(*wanted, m_shared->ntfy))
            ntfy.insert("token"_L1, QString());
    }
    if (!ntfy.isEmpty())
        changes.insert("ntfy"_L1, ntfy);
    return changes;
}

OwnSettings CollectorPages::wantedOwn() const
{
    OwnSettings own = *m_own;
    own.name = m_name->text().simplified();
    own.listen = m_listen->currentData().toString();
    own.port = quint16(m_port->value());
    own.otherComputers = own.role == "secondary"_L1 && m_others->isChecked();
    return own;
}

void CollectorPages::update()
{
    const bool restarts =
        isLoaded() && (m_own->restart || !wantedOwn().changesFrom(*m_own).isEmpty());
    m_restart->setVisible(restarts);
    m_window.okButton()->setText(restarts ? tr("Save and Restart") : tr("OK"));
}

void CollectorPages::applyThen(const PagedDialog::Done &done)
{
    if (!isLoaded()) {
        done(tr("The collector has not told its settings yet."));
        return;
    }
    if (!isShownName(wantedOwn().name)) {
        m_window.showField(m_name);
        done(tr("The collector needs a name of one line."));
        return;
    }
    QString error;
    if (!NtfyAddress::fromJson(QJsonObject{{"address"_L1, m_ntfy->text()}}, error)) {
        m_window.showField(m_ntfy);
        done(error);
        return;
    }
    const QJsonObject changes = sharedChanges();
    if (changes.isEmpty()) {
        saveOwn(done);
        return;
    }
    ask("PUT", "/settings", changes,
        [this, done](const PinnedAnswer &answer, const QString &problem) {
            if (!problem.isEmpty()) {
                done(problem);
                return;
            }
            // Another try sends it no second time.
            QString error;
            if (auto now = SharedSettings::fromJson(answer.json().value_or(QJsonObject()), error))
                m_shared = std::move(now);
            m_ntfyToken->setModified(false);
            saveOwn(done);
        });
}

void CollectorPages::saveOwn(const PagedDialog::Done &done)
{
    const QJsonObject changes = wantedOwn().changesFrom(*m_own);
    if (changes.isEmpty()) {
        finish(done);
        return;
    }
    const bool isNetwork = changes.contains("port"_L1) || changes.contains("listen"_L1);
    ask("PUT", "/settings/own", changes,
        [this, done, isNetwork](const PinnedAnswer &answer, const QString &problem) {
            if (!problem.isEmpty()) {
                m_window.showField(isNetwork ? static_cast<QWidget *>(m_port) : m_name);
                done(problem);
                return;
            }
            m_own = OwnSettings::fromJson(answer.json().value_or(QJsonObject()));
            finish(done);
        });
}

void CollectorPages::finish(const PagedDialog::Done &done)
{
    if (m_own->restart)
        emit restartWanted();
    done({});
}

} // namespace highraven
