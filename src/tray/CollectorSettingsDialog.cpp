#include "tray/CollectorSettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "platform/core/Autostart.h"
#include "secure/ShownName.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHostAddress>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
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

CollectorSettingsDialog::CollectorSettingsDialog(const AppPaths &paths, const QString &name,
                                                 Autostart *autostart, QWidget *parent)
    : PagedDialog(parent),
      m_paths(paths),
      m_autostart(autostart),
      m_owner(PairMachineDialog::ownerOf(paths))
{
    setObjectName(u"collectorSettings"_s);
    setWindowTitle(paths.titled(tr("Collector Settings")));
    addGeneral();
    addLists(name);
    addNotifications();
    addLimits();
    for (QWidget *form : std::as_const(m_forms))
        form->setEnabled(false);
    okButton()->setEnabled(false);
    load();
}

CollectorSettingsDialog::~CollectorSettingsDialog()
{
    if (m_owner)
        m_owner->stopTelling(this);
}

void CollectorSettingsDialog::addGeneral()
{
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    QWidget *page = form->parentWidget();
    m_startedAtSignIn = m_autostart && m_autostart->state() == Autostart::State::On;
    m_startAtSignIn = new QCheckBox(tr("Start the collector when I &sign in"), page);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(m_startedAtSignIn);
    m_startAtSignIn->setEnabled(m_autostart != nullptr);
    form->addRow(m_startAtSignIn);

    m_name = new QLineEdit(page);
    m_name->setObjectName(u"name"_s);
    m_name->setMaxLength(64);
    m_name->setToolTip(tr("What people see for this collector when they pair a machine."));
    form->addRow(tr("&Name:"), m_name);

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
    connect(m_name, &QLineEdit::textChanged, this, &CollectorSettingsDialog::update);
    connect(m_listen, &QComboBox::currentIndexChanged, this, &CollectorSettingsDialog::update);
    connect(m_port, &QSpinBox::valueChanged, this, &CollectorSettingsDialog::update);
    m_forms.append(page);
}

// These speak to the collector by themselves, with a token of its owner each.
void CollectorSettingsDialog::addLists(const QString &name)
{
    const auto add = [this](const auto &make) {
        std::unique_ptr<PinnedClient> owner = PairMachineDialog::ownerOf(m_paths);
        if (!owner)
            return;
        QDialog *page = make(owner.get());
        owner.release()->setParent(page);
        addDialog(page);
    };
    add([this, &name](PinnedClient *owner) {
        return new MachinesDialog(
            owner, name, [paths = m_paths] { return PairMachineDialog::ownerOf(paths); }, this);
    });
    add([this, &name](PinnedClient *owner) { return new ForgeTokensDialog(owner, name, this); });
}

void CollectorSettingsDialog::addNotifications()
{
    QFormLayout *form =
        addForm(u"notifications"_s, tr("Notifications"),
                tr("What you are told of. Whether a computer shows it at all is set in its "
                   "Reporter."));
    QWidget *page = form->parentWidget();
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
    m_guessAfter = addTime(u"guessAfter"_s, tr("When it ma&y wait for:"));
    m_computers = new QComboBox(page);
    m_computers->setObjectName(u"computers"_s);
    m_computers->addItems({tr("the computer I use"), tr("every computer")});
    form->addRow(tr("S&how it on:"), m_computers);

    m_ntfy = new QLineEdit(page);
    m_ntfy->setObjectName(u"ntfy"_s);
    m_ntfy->setPlaceholderText(u"https://ntfy.example/topic"_s);
    m_ntfy->setToolTip(tr("The address of an ntfy topic, for a phone. Empty sends nothing there."));
    form->addRow(tr("Send it to n&tfy too:"), m_ntfy);
    m_ntfyToken = new QLineEdit(page);
    m_ntfyToken->setObjectName(u"ntfyToken"_s);
    m_ntfyToken->setEchoMode(QLineEdit::Password);
    form->addRow(tr("Token f&or ntfy:"), m_ntfyToken);

    const auto follow = [this, needs, guess] {
        guess->setEnabled(needs->isChecked());
        m_guessAfter->setEnabled(needs->isChecked() && guess->isChecked());
    };
    connect(needs, &QCheckBox::toggled, this, follow);
    connect(guess, &QCheckBox::toggled, this, follow);
    follow();
    m_forms.append(page);
}

void CollectorSettingsDialog::addLimits()
{
    QFormLayout *form =
        addForm(u"limits"_s, tr("Time Limits"),
                tr("Sessions are never deleted. Their events are, for good, after the time in the "
                   "last line."));
    QWidget *page = form->parentWidget();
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
        &Rules::backgroundStuck);
    add(u"silentTool"_s, tr("A silent &tool may wait for you after:"), never, &Rules::silentTool,
        tr("For agents that do not say when they wait."));
    add(u"subagentQuiet"_s, tr("A silent s&ubagent has ended after:"), never,
        &Rules::subagentQuiet);
    add(u"ciWait"_s, tr("Stop waiting for &checks after:"), never, &Rules::ciWait);
    add(u"stale"_s, tr("A &silent session is stale after:"), never, &Rules::stale);
    add(u"archiveEnded"_s, tr("&Archive an ended session after:"), never, &Rules::archiveEnded);
    add(u"archiveIdle"_s, tr("Archive any s&ilent session after:"), never, &Rules::archiveIdle);
    add(u"keepEvents"_s, tr("&Keep events for:"), tr("ever"), &Rules::keepEvents,
        tr("More than 30 days: a machine can still send what it kept for so long."));
    m_forms.append(page);
}

void CollectorSettingsDialog::ask(const QByteArray &method, const QByteArray &path,
                                  const QJsonObject &body, const Then &then)
{
    if (!m_owner) {
        then({}, tr("The collector of this computer does not run."));
        return;
    }
    connect(m_owner->send(method, path, body, 10s), &PinnedReply::finished, this,
            [this, then](const PinnedAnswer &answer) {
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

void CollectorSettingsDialog::load()
{
    ask("GET", "/settings", {}, [this](const PinnedAnswer &answer, const QString &problem) {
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
    ask("GET", "/settings/own", {}, [this](const PinnedAnswer &answer, const QString &problem) {
        if (problem.isEmpty())
            m_own = OwnSettings::fromJson(answer.json().value_or(QJsonObject()));
        else
            say(problem);
        showSettings();
    });
}

void CollectorSettingsDialog::showSettings()
{
    if (!isLoaded())
        return;
    m_name->setText(m_own->name);
    if (m_listen->findData(m_own->listen) < 0)
        m_listen->addItem(tr("only %1").arg(m_own->listen), m_own->listen);
    m_listen->setCurrentIndex(m_listen->findData(m_own->listen));
    m_port->setValue(m_own->port);

    const NoticeRules &notices = m_shared->notices;
    for (const Kind &kind : std::as_const(m_kinds))
        kind.box->setChecked(notices.*(kind.value));
    m_after->setValue(notices.after);
    m_guessAfter->setValue(notices.mayNeedInputAfter);
    m_computers->setCurrentIndex(notices.computers == NoticeRules::Computers::All ? 1 : 0);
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
    okButton()->setEnabled(true);
    update();
}

// Only what differs from what the collector said, so that what others change meanwhile stays.
QJsonObject CollectorSettingsDialog::sharedChanges() const
{
    QJsonObject changes;
    Rules rules = m_shared->rules;
    for (const Limit &limit : m_limits)
        rules.*(limit.value) = limit.field->value();
    QJsonObject rulesChanged;
    rules.writeChanges(m_shared->rules, rulesChanged);
    if (!rulesChanged.isEmpty())
        changes.insert("rules"_L1, rulesChanged);

    NoticeRules notices = m_shared->notices;
    for (const Kind &kind : m_kinds)
        notices.*(kind.value) = kind.box->isChecked();
    notices.after = m_after->value();
    notices.mayNeedInputAfter = m_guessAfter->value();
    notices.computers = m_computers->currentIndex() == 1 ? NoticeRules::Computers::All
                                                         : NoticeRules::Computers::InUse;
    QJsonObject noticesChanged;
    notices.writeChanges(m_shared->notices, noticesChanged);
    if (!noticesChanged.isEmpty())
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

OwnSettings CollectorSettingsDialog::wantedOwn() const
{
    OwnSettings own = *m_own;
    own.name = m_name->text().simplified();
    own.listen = m_listen->currentData().toString();
    own.port = quint16(m_port->value());
    return own;
}

void CollectorSettingsDialog::update()
{
    const bool restarts =
        isLoaded() && (m_own->restart || !wantedOwn().changesFrom(*m_own).isEmpty());
    m_restart->setVisible(restarts);
    okButton()->setText(restarts ? tr("Save and Restart") : tr("OK"));
}

void CollectorSettingsDialog::applyThen(const Done &done)
{
    if (!isLoaded()) {
        done(tr("The collector has not told its settings yet."));
        return;
    }
    if (!isShownName(wantedOwn().name)) {
        showPage(u"general"_s);
        done(tr("The collector needs a name of one line."));
        return;
    }
    QString error;
    if (!NtfyAddress::fromJson(QJsonObject{{"address"_L1, m_ntfy->text()}}, error)) {
        showPage(u"notifications"_s);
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

void CollectorSettingsDialog::saveOwn(const Done &done)
{
    const QJsonObject changes = wantedOwn().changesFrom(*m_own);
    if (changes.isEmpty()) {
        finish(done);
        return;
    }
    ask("PUT", "/settings/own", changes,
        [this, done](const PinnedAnswer &answer, const QString &problem) {
            if (!problem.isEmpty()) {
                showPage(u"general"_s);
                done(problem);
                return;
            }
            m_own = OwnSettings::fromJson(answer.json().value_or(QJsonObject()));
            finish(done);
        });
}

void CollectorSettingsDialog::finish(const Done &done)
{
    if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
        QString error;
        if (!m_autostart->setOn(m_startAtSignIn->isChecked(), &error)) {
            done(error);
            return;
        }
        m_startedAtSignIn = m_startAtSignIn->isChecked();
    }
    if (m_own->restart)
        emit restartWanted();
    done({});
}

} // namespace highraven
