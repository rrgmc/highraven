#include "dialogs/MachinesDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/PairMachineDialog.h"
#include "dialogs/PlainText.h"
#include "protocol/Json.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

MachinesDialog::MachinesDialog(PinnedClient *client, const QString &collector,
                               const OwnerClient &owner, QWidget *parent)
    : QDialog(parent), m_client(client), m_owner(owner)
{
    setObjectName(u"machinesDialog"_s);
    setWindowTitle(tr("Paired Machines"));
    auto *intro = dialogs::makeText(this, u"intro"_s,
                                    tr("The machines that are paired with the collector \"%1\".")
                                        .arg(dialogs::shortName(this, collector)));
    m_list = dialogs::makeList(this, u"machines"_s, {tr("Machine"), tr("Last heard from")});
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    if (owner) {
        auto *pairing = buttons->addButton(tr("Pair a Machine..."), QDialogButtonBox::ActionRole);
        pairing->setObjectName(u"pairMachine"_s);
        pairing->setAutoDefault(false);
        connect(pairing, &QPushButton::clicked, this, &MachinesDialog::pair);
        m_secondary = buttons->addButton(tr("Allow as Secondary..."), QDialogButtonBox::ActionRole);
        m_secondary->setObjectName(u"secondary"_s);
        m_secondary->setAutoDefault(false);
        connect(m_secondary, &QPushButton::clicked, this, &MachinesDialog::changeSecondary);
        m_stepDown = buttons->addButton(tr("Step Down..."), QDialogButtonBox::ActionRole);
        m_stepDown->setObjectName(u"stepDown"_s);
        m_stepDown->setAutoDefault(false);
        m_stepDown->hide(); // only while one asks
        connect(m_stepDown, &QPushButton::clicked, this, &MachinesDialog::stepDown);
    }
    m_remove = buttons->addButton(tr("Remove..."), QDialogButtonBox::ActionRole);
    m_remove->setObjectName(u"removeMachine"_s);
    m_remove->setAutoDefault(false);
    connect(m_remove, &QPushButton::clicked, this, &MachinesDialog::remove);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &MachinesDialog::update);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    m_refresh.setSingleShot(true);
    connect(&m_refresh, &QTimer::timeout, this, [this] { ask("GET", "/machines"); });
    update();
    resize(480, 320);
}

MachinesDialog::~MachinesDialog()
{
    if (m_client) // it may be a child of this
        m_client->stopTelling(this);
    // And the owner's clients of answers on their way, which end as the children go, when the
    // parts of this that they would tell are gone.
    for (PinnedClient *owner : findChildren<PinnedClient *>(Qt::FindDirectChildrenOnly))
        owner->stopTelling(this);
}

void MachinesDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!event->spontaneous()) {
        m_refresh.start(0ms);
        askRole();
    }
}

// A secondary is never copied from (docs/one-app.md, "Primary and secondary"), so its owner has no
// machine to allow as one. A collector too old to say keeps the button.
void MachinesDialog::askRole()
{
    if (!m_secondary || !m_client)
        return;
    connect(m_client->send("GET", "/settings", {}, 10s), &PinnedReply::finished, this,
            [this](const PinnedAnswer &answer) {
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (answer.status == 200 && json.value("role"_L1) == "secondary"_L1)
                    m_secondary->hide();
            });
}

void MachinesDialog::ask(const QByteArray &method, const QByteArray &path)
{
    if (!m_client) {
        say(tr("This computer does not know that collector any more."));
        return;
    }
    const bool isList = method == "GET";
    connect(m_client->send(method, path, {}, 10s), &PinnedReply::finished, this,
            [this, isList](const PinnedAnswer &answer) {
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (answer.result != PinnedAnswer::Result::Answered)
                    say(tr("The collector does not answer."));
                else if (answer.status >= 300 && answer.status != 404)
                    say(json.value("message"_L1).toString());
                else
                    say({});
                // After them, those of a primary that this collector took the place of, which have
                // not moved here yet (docs/protocol.md, "A computer moving").
                if (isList && answer.status == 200)
                    showMachines(fromJsonArray<Machine>(json.value("machines"_L1).toArray()) +
                                 fromJsonArray<Machine>(json.value("waiting"_L1).toArray()));
                m_refresh.start(isList ? m_pause : 0ms); // at once after a change
            });
}

const Machine *MachinesDialog::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_machines.size() ? &m_machines.at(row) : nullptr;
}

void MachinesDialog::showMachines(const QList<Machine> &machines)
{
    if (machines == m_machines)
        return;
    std::pair<qint64, QString> chosen =
        current() ? std::pair(current()->id, current()->from) : std::pair(qint64(0), QString());
    m_machines = machines;
    m_list->clear();
    for (const Machine &machine : machines) {
        QString name = machine.isAsking   ? tr("%1 (this computer)").arg(machine.name)
                       : machine.isLocal  ? tr("%1 (the collector's own)").arg(machine.name)
                       : machine.isViewer ? tr("%1, a viewer").arg(machine.name)
                                          : machine.name;
        if (!machine.from.isEmpty())
            name = tr("%1, from %2, has not moved yet").arg(machine.name, machine.from);
        else if (machine.secondary == "allowed"_L1)
            name = tr("%1, a secondary").arg(name);
        else if (machine.secondary == "asked"_L1)
            name = tr("%1, asks to work as a secondary").arg(name);
        if (machine.stepDown == "asked"_L1)
            name = tr("%1, asks to become the primary").arg(name);
        else if (machine.stepDown == "took_place"_L1)
            name = tr("%1, took the place of this collector").arg(name);
        const QString heard =
            isSet(machine.lastHeard)
                ? QLocale().toString(QDateTime::fromStdTimePoint(machine.lastHeard).toLocalTime(),
                                     QLocale::ShortFormat)
                : tr("never");
        auto *item = new QTreeWidgetItem(m_list, {name, heard});
        item->setToolTip(0, dialogs::plainToolTip(name));
        // The one that asks, when nothing is chosen: the window may have opened for it.
        if (std::pair(machine.id, machine.from) == chosen ||
            (chosen.first == 0 && !machine.stepDown.isEmpty() && m_stepDown)) {
            item->setSelected(true);
            chosen = {machine.id, machine.from};
        }
    }
    update();
}

void MachinesDialog::update()
{
    const Machine *machine = current();
    // By mistake that is quickly done, as another entry can have the same name, and the computer
    // does not pair again by itself. The command `machines remove` still does it. One that has not
    // moved here yet was another collector's own.
    const bool isOwn = machine && machine->isLocal && machine->from.isEmpty();
    m_remove->setEnabled(machine && !isOwn);
    m_remove->setToolTip(isOwn ? tr("The collector's own computer cannot be removed here")
                               : QString());
    if (!m_secondary)
        return;
    // The collector's own machine has no collector of its own to copy, and a phone or tablet none
    // that could.
    m_secondary->setEnabled(machine && !machine->isLocal && !machine->isViewer &&
                            machine->from.isEmpty());
    m_secondary->setText(machine && machine->secondary == "allowed"_L1
                             ? tr("Take Back Secondary...")
                             : tr("Allow as Secondary..."));
    const bool asks =
        std::ranges::any_of(m_machines, [](const Machine &one) { return !one.stepDown.isEmpty(); });
    m_stepDown->setVisible(asks);
    m_stepDown->setEnabled(machine && !machine->stepDown.isEmpty());
}

void MachinesDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

void MachinesDialog::remove()
{
    const Machine *found = current();
    if (!found)
        return;
    const Machine machine = *found; // the list can change while the question is open
    QMessageBox question(
        QMessageBox::Question, tr("Remove machine"),
        tr("Remove \"%1\" from the collector?").arg(dialogs::shortName(this, machine.name)),
        QMessageBox::Cancel, this);
    question.setObjectName(u"confirmRemove"_s);
    question.setTextFormat(Qt::PlainText);
    question.setInformativeText(
        !machine.from.isEmpty() ? tr("It has not moved here from %1, so it cannot move here any "
                                     "more: it can still pair "
                                     "again.")
                                      .arg(machine.from)
        : machine.isAsking
            ? tr("This computer then sends it nothing more and cannot see its sessions, until it "
                 "is paired again. What it has sent stays.")
        : machine.isViewer
            ? tr("It then cannot see the sessions, until it is paired again. It had the tokens for "
                 "GitHub and GitLab: if it is lost, revoke them there.")
            : tr("It then sends nothing more and cannot see the sessions, until it is paired "
                 "again. What it has sent stays. It had the tokens for GitHub and GitLab: if it is "
                 "lost, revoke them there."));
    auto *yes = question.addButton(tr("Remove"), QMessageBox::DestructiveRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() == yes)
        ask("DELETE", (machine.from.isEmpty() ? "/machines/" : "/machines/waiting/") +
                          QByteArray::number(machine.id));
}

void MachinesDialog::changeSecondary()
{
    const Machine *found = current();
    if (!found)
        return;
    const Machine machine = *found; // the list can change while the question is open
    const QString name = dialogs::shortName(this, machine.name);
    const bool allow = machine.secondary != "allowed"_L1;
    QMessageBox question(QMessageBox::Question, tr("Secondary"),
                         allow ? tr("Let \"%1\" work as a secondary?").arg(name)
                               : tr("Take back that \"%1\" works as a secondary?").arg(name),
                         QMessageBox::Cancel, this);
    question.setObjectName(u"confirmSecondary"_s);
    question.setTextFormat(Qt::PlainText);
    question.setInformativeText(
        allow ? tr("Its collector gets a copy of the settings, with the tokens for GitHub and "
                   "GitLab. If that machine is lost, revoke them there.")
              : tr("The token of its collector stops working at once, and it deletes its copy of "
                   "the tokens for GitHub and GitLab when it hears of it. One that is lost or "
                   "offline keeps them, so revoke them at GitHub and GitLab too."));
    auto *yes = question.addButton(allow ? tr("Allow") : tr("Take Back"),
                                   allow ? QMessageBox::AcceptRole : QMessageBox::DestructiveRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() != yes)
        return;
    sendAsOwner("PUT", "/machines/" + QByteArray::number(machine.id) + "/secondary",
                {{"allow"_L1, allow}});
}

// docs/protocol.md, "Stepping down". While it is asked, the other one is still a secondary: a no
// leaves it so. Once it took this one's place, there is no no: two primaries would each have some
// of the computers.
void MachinesDialog::stepDown()
{
    const Machine *found = current();
    if (!found || found->stepDown.isEmpty())
        return;
    const Machine machine = *found; // the list can change while the question is open
    const QString name = dialogs::shortName(this, machine.name);
    // Without a Watcher beside it, it has no computer that could move: it can only be turned off.
    const bool hasOwnComputer = std::ranges::any_of(m_machines, &Machine::isLocal);
    const bool tookPlace = machine.stepDown == "took_place"_L1;
    QMessageBox question(QMessageBox::Question, tr("Step Down"), QString(), QMessageBox::Cancel,
                         this);
    question.setObjectName(u"confirmStepDown"_s);
    question.setTextFormat(Qt::PlainText);
    if (tookPlace) {
        const QString date = QLocale().toString(
            QDateTime::fromStdTimePoint(machine.tookPlaceAt).toLocalTime().date(),
            QLocale::LongFormat);
        question.setText(hasOwnComputer
                             ? tr("\"%1\" took the place of this one on %2. Make this a secondary "
                                  "of \"%1\", or turn it off?")
                                   .arg(name, date)
                             : tr("\"%1\" took the place of this one on %2. Turn this one off?")
                                   .arg(name, date));
    } else {
        question.setText(hasOwnComputer
                             ? tr("\"%1\" asks to become the primary in place of this one. This "
                                  "one then becomes its secondary. Step down?")
                                   .arg(name)
                             : tr("\"%1\" asks to become the primary in place of this one. This "
                                  "one is then turned off. Step down?")
                                   .arg(name));
    }
    question.setInformativeText(
        tr("The computers that report here are told to move to \"%1\", each after a yes on it, "
           "with no pairing. The settings here cannot be changed any more. This cannot be undone "
           "here.")
            .arg(name));
    QPushButton *secondary = nullptr;
    if (hasOwnComputer) {
        secondary = question.addButton(tookPlace ? tr("Make It a Secondary") : tr("Step Down"),
                                       QMessageBox::AcceptRole);
        secondary->setObjectName(u"stepDownSecondary"_s);
    }
    QPushButton *off =
        question.addButton(hasOwnComputer ? tr("Turn It Off") : tr("Step Down and Turn Off"),
                           hasOwnComputer ? QMessageBox::ActionRole : QMessageBox::AcceptRole);
    off->setObjectName(u"stepDownOff"_s);
    QPushButton *no = nullptr;
    if (!tookPlace) {
        no = question.addButton(tr("Refuse"), QMessageBox::RejectRole);
        no->setObjectName(u"stepDownRefuse"_s);
    }
    question.setDefaultButton(QMessageBox::Cancel);
    question.setEscapeButton(QMessageBox::Cancel);
    question.exec();
    const QAbstractButton *clicked = question.clickedButton();
    QJsonObject body;
    if (clicked && clicked == secondary)
        body = {{"allow"_L1, true}, {"then"_L1, "secondary"_L1}};
    else if (clicked == off)
        body = {{"allow"_L1, true}, {"then"_L1, "off"_L1}};
    else if (clicked && clicked == no)
        body = {{"allow"_L1, false}};
    else
        return;
    sendAsOwner("PUT", "/machines/" + QByteArray::number(machine.id) + "/primary", body);
}

void MachinesDialog::sendAsOwner(const QByteArray &method, const QByteArray &path,
                                 const QJsonObject &body)
{
    std::unique_ptr<PinnedClient> owner = m_owner();
    if (!owner) {
        say(tr("The collector of this computer does not run."));
        return;
    }
    PinnedClient *client = owner.release();
    client->setParent(this);
    connect(client->send(method, path, body, 10s), &PinnedReply::finished, this,
            [this, client](const PinnedAnswer &answer) {
                client->deleteLater();
                if (answer.result != PinnedAnswer::Result::Answered)
                    say(tr("The collector does not answer."));
                else if (answer.status >= 300)
                    say(answer.json().value_or(QJsonObject()).value("message"_L1).toString());
                else
                    say({});
                m_refresh.start(0ms);
            });
}

void MachinesDialog::pair()
{
    std::unique_ptr<PinnedClient> owner = m_owner();
    if (!owner) {
        say(tr("The collector of this computer does not run."));
        return;
    }
    PairMachineDialog(std::move(owner), this).exec();
    m_refresh.start(0ms);
}

} // namespace highraven
