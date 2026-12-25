#include "tray/CollectorPages.h"

#include "dialogs/CategoriesDialog.h"
#include "dialogs/DialogParts.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "secure/ShownName.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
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

const QString kOnlyHere = u"127.0.0.1"_s; // what CollectorConfig makes of "localhost"

// Where a token for ntfy goes.
bool isSameServer(const NtfyAddress &a, const NtfyAddress &b)
{
    return a.server.scheme() == b.server.scheme() && a.server.host() == b.server.host() &&
           a.server.port() == b.server.port();
}

} // namespace

CollectorPages::CollectorPages(PagedDialog &window, QFormLayout *own, const AppPaths &paths,
                               const QString &name)
    : QObject(&window),
      m_window(window),
      m_paths(paths),
      m_ownPage(own->parentWidget()->objectName()),
      m_owner(PairMachineDialog::ownerOf(paths))
{
    addOwn(own);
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

void CollectorPages::addOwn(QFormLayout *form)
{
    QWidget *page = form->parentWidget();
    m_name = new QLineEdit(page);
    m_name->setObjectName(u"name"_s);
    m_name->setMaxLength(64);
    m_name->setToolTip(tr("What people see for this collector when they pair a machine."));
    form->addRow(tr("&Name:"), m_name);

    // A secondary's switch (docs/one-app.md, "A secondary for other computers").
    m_others = new QCheckBox(tr("Let &other computers report to this one"), page);
    m_others->setObjectName(u"otherComputers"_s);
    m_others->setToolTip(
        tr("They pair with this collector as with any, with the number, and are not those of the "
           "primary. Turned off, they stay paired, and their events wait until it is on again."));
    m_others->hide();
    form->addRow(m_others);

    m_listen = new QComboBox(page);
    m_listen->setObjectName(u"listen"_s);
    m_listen->addItem(tr("every network of this computer"), QString());
    m_listen->addItem(tr("only programs of this computer"), kOnlyHere);
    const QList<QHostAddress> all = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : all) {
        if (!address.isLoopback() && !address.isLinkLocal())
            m_listen->addItem(tr("only %1").arg(address.toString()), address.toString());
    }
    form->addRow(tr("&Reached from:"), m_listen);
    m_listenHere = dialogs::makeText(
        page, u"listenHere"_s,
        tr("A secondary is reached from this computer only, until other computers may report "
           "to it."));
    m_listenHere->hide();
    form->addRow(m_listenHere);
    // A secondary's copying, with what went wrong (docs/one-app.md, "Copying").
    m_copyState = dialogs::makeText(page, u"copyState"_s);
    m_copyState->hide();
    form->addRow(m_copyState);

    m_port = new QSpinBox(page);
    m_port->setObjectName(u"port"_s);
    m_port->setRange(0, 65535);
    m_port->setSpecialValueText(tr("any free one"));
    form->addRow(tr("&Port:"), m_port);

    m_restart = dialogs::makeText(
        page, u"restart"_s,
        tr("The collector restarts for this, which takes a moment. The machines stay paired, and "
           "keep their events until it is back."));
    m_restart->hide();
    form->addRow(m_restart);
    connect(m_name, &QLineEdit::textChanged, this, &CollectorPages::update);
    connect(m_listen, &QComboBox::currentIndexChanged, this, &CollectorPages::update);
    connect(m_port, &QSpinBox::valueChanged, this, &CollectorPages::update);
    connect(m_others, &QCheckBox::toggled, this, [this] {
        showReach();
        update();
    });
    m_forms << m_name << m_others << m_listen << m_port;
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
    QFormLayout *form =
        m_window.addForm(u"notifications"_s, tr("Notifications"),
                         tr("What you are told of. Whether a computer shows it at all is set in "
                            "its own settings."));
    QWidget *page = form->parentWidget();
    m_copied << dialogs::makeText(page, u"copiedNotifications"_s);
    form->addRow(m_copied.last());
    const auto addKind = [&](const QString &name, const QString &text, bool NoticeRules::*value) {
        auto *box = new QCheckBox(text, page);
        box->setObjectName(name);
        form->addRow(box);
        m_kinds.append({box, value});
        return box;
    };
    const QCheckBox *needs =
        addKind(u"needsInput"_s, tr("A session &needs input"), &NoticeRules::needsInput);
    QCheckBox *guess =
        addKind(u"mayNeedInput"_s, tr("A session &may need input"), &NoticeRules::mayNeedInput);
    guess->setToolTip(tr("For agents that do not say when they wait."));
    addKind(u"error"_s, tr("A turn ended with an &error"), &NoticeRules::error);
    addKind(u"stuck"_s, tr("A session is possibly &stuck"), &NoticeRules::stuck);
    addKind(u"ciFailed"_s, tr("The &checks of a pull request failed"), &NoticeRules::ciFailed);
    addKind(u"prMerged"_s, tr("A pull request was mer&ged"), &NoticeRules::prMerged);
    addKind(u"prBlocked"_s, tr("A session stopped, and its pull request is &blocked"),
            &NoticeRules::prBlocked)
        ->setToolTip(tr("A check failed, it has a conflict, or changes were requested."));
    addKind(u"readyToMerge"_s, tr("A pull request is rea&dy to merge"), &NoticeRules::readyToMerge);
    addKind(u"allMerged"_s, tr("&All pull requests of a session are merged"),
            &NoticeRules::allMerged)
        ->setToolTip(tr("Once nothing of the session is left open and it has stopped."));
    addKind(u"notLanded"_s, tr("Work was &left on a branch without a pull request"),
            &NoticeRules::notLanded)
        ->setToolTip(tr("Half an hour after the session stopped."));

    const auto addTime = [&](const QString &name, const QString &text) {
        auto *field = new DurationField(tr("at once"), page);
        field->setObjectName(name);
        form->addRow(text, field);
        return field;
    };
    m_after = addTime(u"after"_s, tr("Tell me when it &waits for:"));
    m_after->setToolTip(tr("While it is stopped until you answer."));
    m_canWaitAfter = addTime(u"canWaitAfter"_s, tr("When the answe&r can wait:"));
    m_canWaitAfter->setToolTip(
        tr("For a question that nothing stops for, and for pull requests that are ready to merge "
           "or merged. Never sooner than the time above."));
    m_guessAfter = addTime(u"guessAfter"_s, tr("When it ma&y wait for:"));
    m_computers = new QComboBox(page);
    m_computers->setObjectName(u"computers"_s);
    m_computers->addItems({tr("the computer I use"), tr("every computer")});
    form->addRow(tr("S&how it on:"), m_computers);
    m_phones = new QComboBox(page);
    m_phones->setObjectName(u"phones"_s);
    m_phones->addItems({tr("always"), tr("only when I am away")});
    form->addRow(tr("Send it to &phones and ntfy:"), m_phones);
    m_awayAfter = addTime(u"awayAfter"_s, tr("Away when no computer is &used for:"));

    m_ntfy = new QLineEdit(page);
    m_ntfy->setObjectName(u"ntfy"_s);
    m_ntfy->setPlaceholderText(u"https://ntfy.example/topic"_s);
    m_ntfy->setToolTip(tr("The address of an ntfy topic, for a phone. Empty sends nothing there."));
    form->addRow(tr("Address for n&tfy:"), m_ntfy);
    m_ntfyToken = new QLineEdit(page);
    m_ntfyToken->setObjectName(u"ntfyToken"_s);
    m_ntfyToken->setEchoMode(QLineEdit::Password);
    form->addRow(tr("Token f&or ntfy:"), m_ntfyToken);
    m_ntfyUnused = dialogs::makeText(
        page, u"ntfyUnused"_s,
        tr("Only the primary sends to ntfy, or both would. This one keeps its address, for when it "
           "is the primary."));
    form->addRow(m_ntfyUnused);

    m_follow = [this, needs, guess] {
        guess->setEnabled(needs->isChecked());
        m_guessAfter->setEnabled(needs->isChecked() && guess->isChecked());
        // The computers say when they were used only when one of them is chosen.
        const bool canTell = m_computers->currentIndex() == 0;
        if (!canTell)
            m_phones->setCurrentIndex(0);
        m_phones->setEnabled(canTell);
        m_phones->setToolTip(
            canTell ? tr("The phones and tablets paired with this collector, and ntfy.")
                    : tr("\"Only when I am away\" needs \"the computer I use\" above: else no "
                         "computer says when it was used."));
        m_awayAfter->setEnabled(m_phones->currentIndex() == 1);
    };
    connect(needs, &QCheckBox::toggled, this, m_follow);
    connect(guess, &QCheckBox::toggled, this, m_follow);
    connect(m_computers, &QComboBox::currentIndexChanged, this, m_follow);
    connect(m_phones, &QComboBox::currentIndexChanged, this, m_follow);
    m_follow();
    m_forms.append(page);
}

void CollectorPages::addLimits()
{
    QFormLayout *form = m_window.addForm(
        u"limits"_s, tr("Time Limits"),
        tr("Old events and sessions are deleted for good, after the times in the last two "
           "lines."));
    QWidget *page = form->parentWidget();
    m_copied << dialogs::makeText(page, u"copiedLimits"_s);
    form->addRow(m_copied.last());
    const auto add = [&](const QString &name, const QString &text, const QString &whenNone,
                         Rules::Duration Rules::*value, const QString &more = {}) {
        auto *field = new DurationField(whenNone, page);
        field->setObjectName(name);
        field->setToolTip(more);
        form->addRow(text, field);
        m_limits.append({field, value});
    };
    const QString never = tr("never");
    add(u"stuckLimit"_s, tr("A &working session is possibly stuck after:"), never, &Rules::stuck);
    add(u"backgroundStuck"_s, tr("One that works in the &background, after:"), never,
        &Rules::backgroundStuck,
        tr("With subagents. One that has only left a command or a server running counts as "
           "idle after it."));
    add(u"prAfterWork"_s, tr("A pull request &needs you, after its session stops:"), tr("at once"),
        &Rules::prAfterWork,
        tr("While a session works, a pull request of it that is blocked or ready to merge shows "
           "beside it, as the session may still see to it. It needs you this long after the "
           "session stops."));
    add(u"silentTool"_s, tr("A silent &tool may wait for you after:"), never, &Rules::silentTool,
        tr("For agents that do not say when they wait."));
    add(u"subagentQuiet"_s, tr("A silent s&ubagent has ended after:"), never,
        &Rules::subagentQuiet);
    add(u"ciWait"_s, tr("Stop waiting for &checks after:"), never, &Rules::ciWait);
    add(u"stale"_s, tr("A &silent session is stale after:"), never, &Rules::stale);
    add(u"archiveEnded"_s, tr("&Hide an ended session after:"), never, &Rules::archiveEnded);
    add(u"archiveIdle"_s, tr("Hide any s&ilent session after:"), never, &Rules::archiveIdle);
    add(u"keepEvents"_s, tr("&Keep events for:"), tr("ever"), &Rules::keepEvents,
        tr("More than 30 days: a machine can still send what it kept for so long."));
    add(u"keepSessions"_s, tr("&Delete a hidden session after:"), never, &Rules::keepSessions,
        tr("Counted from its last event. A session that is on hold, muted or ongoing stays. None "
           "is deleted before its events are, so none is while events are kept for ever."));
    m_forms.append(page);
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
                else if (answer.status == 404)
                    problem = tr("The collector is too old for this. Update it, or change its "
                                 "config.json by hand.");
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
        m_listen->addItem(tr("only %1").arg(m_own->listen), m_own->listen);
    m_listen->setCurrentIndex(m_listen->findData(m_own->listen));
    m_port->setValue(m_own->port);
    m_others->setChecked(m_own->otherComputers);

    const NoticeRules &notices = m_shared->notices;
    for (const Kind &kind : std::as_const(m_kinds))
        kind.box->setChecked(notices.*(kind.value));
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
    emit loaded();
}

// docs/one-app.md, "What is copied": the secondary refuses every change of it, and ntfy is its own.
void CollectorPages::showCopied()
{
    const bool isCopy = m_shared->isSecondary();
    // Their own again on one that was made the primary.
    for (const Kind &kind : std::as_const(m_kinds))
        kind.box->setEnabled(!isCopy);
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
        m_window.showPage(m_ownPage);
        done(tr("The collector needs a name of one line."));
        return;
    }
    QString error;
    if (!NtfyAddress::fromJson(QJsonObject{{"address"_L1, m_ntfy->text()}}, error)) {
        m_window.showPage(u"notifications"_s);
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
    ask("PUT", "/settings/own", changes,
        [this, done](const PinnedAnswer &answer, const QString &problem) {
            if (!problem.isEmpty()) {
                m_window.showPage(m_ownPage);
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
