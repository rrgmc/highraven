#include "tray/CollectorSettingsDialog.h"

#include "collector/Collector.h"
#include "dialogs/DialogParts.h"
#include "dialogs/DurationField.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "secure/ShownName.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPushButton>
#include <QSpinBox>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kOnlyHere = u"127.0.0.1"_s; // what CollectorConfig makes of "localhost"

} // namespace

CollectorSettingsDialog::CollectorSettingsDialog(Collector &collector, const AppPaths &paths,
                                                 QWidget *parent)
    : PagedDialog(parent), m_collector(collector), m_paths(paths), m_before(collector.config())
{
    setObjectName(u"collectorSettings"_s);
    setWindowTitle(paths.titled(tr("Collector Settings")));
    // It can have been edited by hand since the collector started.
    QString error;
    if (const auto config = CollectorConfig::load(paths, error))
        m_before = *config;
    addGeneral();
    addLists();
    addNotifications();
    addLimits();
    update();
    say(error);
}

void CollectorSettingsDialog::addGeneral()
{
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    QWidget *page = form->parentWidget();
    const Autostart *autostart = m_collector.autostart();
    m_startedAtSignIn = autostart && autostart->state() == Autostart::State::On;
    m_startAtSignIn = new QCheckBox(tr("Start the collector when I &sign in"), page);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(m_startedAtSignIn);
    m_startAtSignIn->setEnabled(autostart != nullptr);
    form->addRow(m_startAtSignIn);

    m_name = new QLineEdit(m_before.name, page);
    m_name->setObjectName(u"name"_s);
    m_name->setMaxLength(64);
    m_name->setToolTip(tr("What people see for this collector when they pair a machine."));
    form->addRow(tr("&Name:"), m_name);

    m_listen = new QComboBox(page);
    m_listen->setObjectName(u"listen"_s);
    m_listen->addItem(tr("every network of this computer"), QString());
    m_listen->addItem(tr("only programs of this computer"), kOnlyHere);
    QStringList addresses;
    const QList<QHostAddress> all = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : all) {
        if (!address.isLoopback() && !address.isLinkLocal())
            addresses.append(address.toString());
    }
    if (const QString &now = m_before.listen;
        !now.isEmpty() && now != kOnlyHere && !addresses.contains(now))
        addresses.prepend(now);
    for (const QString &address : std::as_const(addresses))
        m_listen->addItem(tr("only %1").arg(address), address);
    m_listen->setCurrentIndex(m_listen->findData(m_before.listen));
    form->addRow(tr("&Reached from:"), m_listen);

    m_shownPort = m_before.port.value_or(m_paths.ports().collector);
    m_port = new QSpinBox(page);
    m_port->setObjectName(u"port"_s);
    m_port->setRange(0, 65535);
    m_port->setSpecialValueText(tr("any free one"));
    m_port->setValue(m_shownPort);
    form->addRow(tr("&Port:"), m_port);

    m_restart = dialogs::makeText(
        page, u"restart"_s,
        tr("The collector restarts for this, which takes a moment. The machines stay paired, and "
           "keep their events until it is back."));
    form->addRow(m_restart);
    connect(m_name, &QLineEdit::textChanged, this, &CollectorSettingsDialog::update);
    connect(m_listen, &QComboBox::currentIndexChanged, this, &CollectorSettingsDialog::update);
    connect(m_port, &QSpinBox::valueChanged, this, &CollectorSettingsDialog::update);
}

// These speak to the collector as the UI does, with the token of its owner.
void CollectorSettingsDialog::addLists()
{
    const auto add = [this](const auto &make) {
        std::unique_ptr<PinnedClient> owner = PairMachineDialog::ownerOf(m_paths);
        if (!owner)
            return;
        QDialog *page = make(owner.get());
        owner.release()->setParent(page);
        addDialog(page);
    };
    add([this](PinnedClient *owner) {
        return new MachinesDialog(
            owner, m_collector.name(),
            [paths = m_paths] { return PairMachineDialog::ownerOf(paths); }, this);
    });
    add([this](PinnedClient *owner) {
        return new ForgeTokensDialog(owner, m_collector.name(), this);
    });
}

void CollectorSettingsDialog::addNotifications()
{
    const NoticeRules &rules = m_before.notices;
    QFormLayout *form =
        addForm(u"notifications"_s, tr("Notifications"),
                tr("What you are told of. Whether a computer shows it at all is set in its "
                   "Reporter."));
    QWidget *page = form->parentWidget();
    const auto addKind = [&](const QString &name, const QString &text, bool NoticeRules::*value) {
        auto *box = new QCheckBox(text, page);
        box->setObjectName(name);
        box->setChecked(rules.*value);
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

    const auto addTime = [&](const QString &name, const QString &text,
                             std::chrono::milliseconds value) {
        auto *field = new DurationField(tr("at once"), page);
        field->setObjectName(name);
        field->setValue(value);
        form->addRow(text, field);
        return field;
    };
    m_after = addTime(u"after"_s, tr("Tell me when it &waits for:"), rules.after);
    m_guessAfter = addTime(u"guessAfter"_s, tr("When it ma&y wait for:"), rules.mayNeedInputAfter);
    m_computers = new QComboBox(page);
    m_computers->setObjectName(u"computers"_s);
    m_computers->addItems({tr("the computer I use"), tr("every computer")});
    m_computers->setCurrentIndex(rules.computers == NoticeRules::Computers::All ? 1 : 0);
    form->addRow(tr("S&how it on:"), m_computers);

    m_ntfy = new QLineEdit(m_before.ntfy.address(), page);
    m_ntfy->setObjectName(u"ntfy"_s);
    m_ntfy->setPlaceholderText(u"https://ntfy.example/topic"_s);
    m_ntfy->setToolTip(tr("The address of an ntfy topic, for a phone. Empty sends nothing there."));
    form->addRow(tr("Send it to n&tfy too:"), m_ntfy);
    m_ntfyToken = new QLineEdit(m_before.ntfy.token, page);
    m_ntfyToken->setObjectName(u"ntfyToken"_s);
    m_ntfyToken->setEchoMode(QLineEdit::Password);
    m_ntfyToken->setPlaceholderText(tr("only when the topic needs one"));
    form->addRow(tr("Token f&or ntfy:"), m_ntfyToken);

    const auto follow = [this, needs, guess] {
        guess->setEnabled(needs->isChecked());
        m_guessAfter->setEnabled(needs->isChecked() && guess->isChecked());
    };
    connect(needs, &QCheckBox::toggled, this, follow);
    connect(guess, &QCheckBox::toggled, this, follow);
    follow();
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
        field->setValue(m_before.rules.*value);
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
}

CollectorConfig CollectorSettingsDialog::wanted() const
{
    CollectorConfig config = m_before;
    config.name = m_name->text().simplified();
    config.listen = m_listen->currentData().toString();
    if (m_port->value() != m_shownPort)
        config.port = quint16(m_port->value());
    for (const Kind &kind : m_kinds)
        config.notices.*(kind.value) = kind.box->isChecked();
    config.notices.after = m_after->value();
    config.notices.mayNeedInputAfter = m_guessAfter->value();
    config.notices.computers = m_computers->currentIndex() == 1 ? NoticeRules::Computers::All
                                                                : NoticeRules::Computers::InUse;
    for (const Limit &limit : m_limits)
        config.rules.*(limit.value) = limit.field->value();
    return config;
}

void CollectorSettingsDialog::update()
{
    const bool restarts = m_collector.needsRestart(wanted());
    m_restart->setVisible(restarts);
    okButton()->setText(restarts ? tr("Save and Restart") : tr("OK"));
}

QString CollectorSettingsDialog::apply()
{
    CollectorConfig config = wanted();
    if (!isShownName(config.name)) {
        showPage(u"general"_s);
        return tr("The collector needs a name of one line.");
    }
    QString error;
    const auto ntfy = NtfyAddress::fromJson(
        QJsonObject{{"address"_L1, m_ntfy->text()}, {"token"_L1, m_ntfyToken->text()}}, error);
    if (!ntfy) {
        showPage(u"notifications"_s);
        return error;
    }
    config.ntfy = *ntfy;
    const bool restarts = m_collector.needsRestart(config);
    if (!m_collector.changeConfig(m_before, config, &error))
        return error;
    m_before = config; // another try writes it no second time
    m_shownPort = m_port->value();
    if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
        if (!m_collector.autostart()->setOn(m_startAtSignIn->isChecked(), &error))
            return error;
        m_startedAtSignIn = m_startAtSignIn->isChecked();
    }
    if (restarts)
        m_collector.restart();
    return {};
}

} // namespace highraven
