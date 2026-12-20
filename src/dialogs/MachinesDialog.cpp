#include "dialogs/MachinesDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/PairMachineDialog.h"
#include "protocol/Json.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QTreeWidget>
#include <QVBoxLayout>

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
}

void MachinesDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!event->spontaneous())
        m_refresh.start(0ms);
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
                if (isList && answer.status == 200)
                    showMachines(fromJsonArray<Machine>(json.value("machines"_L1).toArray()));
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
    const qint64 chosen = current() ? current()->id : 0;
    m_machines = machines;
    m_list->clear();
    for (const Machine &machine : machines) {
        const QString name = machine.isAsking  ? tr("%1 (this computer)").arg(machine.name)
                             : machine.isLocal ? tr("%1 (the collector's own)").arg(machine.name)
                                               : machine.name;
        const QString heard =
            isSet(machine.lastHeard)
                ? QLocale().toString(QDateTime::fromStdTimePoint(machine.lastHeard).toLocalTime(),
                                     QLocale::ShortFormat)
                : tr("never");
        auto *item = new QTreeWidgetItem(m_list, {name, heard});
        item->setToolTip(0, name);
        if (machine.id == chosen)
            item->setSelected(true);
    }
    update();
}

void MachinesDialog::update()
{
    m_remove->setEnabled(current() != nullptr);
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
        machine.isAsking
            ? tr("This computer then sends it nothing more and cannot see its sessions, until it "
                 "is "
                 "paired again. What it has sent stays.")
            : tr("It then sends nothing more and cannot see the sessions, until it is paired "
                 "again. What it has sent stays."));
    auto *yes = question.addButton(tr("Remove"), QMessageBox::DestructiveRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() == yes)
        ask("DELETE", "/machines/" + QByteArray::number(machine.id));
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
