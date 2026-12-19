#include "dialogs/CollectorsDialog.h"

#include "dialogs/ConnectDialog.h"
#include "dialogs/DialogParts.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>

namespace highraven
{

using namespace Qt::StringLiterals;

CollectorsDialog::CollectorsDialog(CollectorWatch &watch, const AppPaths &paths, QWidget *parent)
    : QDialog(parent), m_watch(watch), m_paths(paths)
{
    setObjectName(u"collectorsDialog"_s);
    setWindowTitle(tr("Collectors"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("This computer sends its sessions to all of these. The first one that answers is the "
           "one in use: for the dashboards, and for notifications."));
    m_list =
        dialogs::makeList(this, u"collectors"_s, {tr("Collector"), tr("Address"), tr("State")});
    m_addresses = new QLineEdit(this);
    m_addresses->setObjectName(u"addresses"_s);
    m_addresses->setPlaceholderText(tr("home.example, 192.0.2.7"));
    m_addresses->setToolTip(tr("For a collector that the search cannot find, such as one over a "
                               "VPN. With commas between them."));
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();

    auto *side = new QVBoxLayout;
    const auto add = [&](const QString &text, const QString &name, auto command) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, command);
        side->addWidget(button);
        return button;
    };
    add(tr("Connect..."), u"connect"_s, [this] {
        if (ConnectDialog(m_paths, this).exec() == Accepted)
            m_watch.lookNow();
    });
    m_remove = add(tr("Remove..."), u"removeCollector"_s, [this] { remove(); });
    side->addSpacing(12);
    m_up = add(tr("Move Up"), u"moveUp"_s, [this] { move(-1); });
    m_down = add(tr("Move Down"), u"moveDown"_s, [this] { move(1); });
    side->addStretch(1);

    auto *row = new QHBoxLayout;
    row->addWidget(m_list, 1);
    row->addLayout(side);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Also look for it at:"), m_addresses);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false); // Enter is for the field
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addLayout(row, 1);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &CollectorsDialog::update);
    connect(m_addresses, &QLineEdit::editingFinished, this, &CollectorsDialog::saveAddresses);
    connect(&watch, &CollectorWatch::listChanged, this, &CollectorsDialog::refresh);
    connect(&watch, &CollectorWatch::stateChanged, this, &CollectorsDialog::refresh);
    connect(&watch, &CollectorWatch::currentChanged, this, &CollectorsDialog::refresh);
    connect(&watch, &CollectorWatch::forgotten, this, [this](const QString &name, bool wasTold) {
        if (!wasTold)
            say(tr("\"%1\" did not answer, so this computer is still on its list. Remove it there "
                   "too.")
                    .arg(dialogs::shortName(this, name)));
    });
    refresh();
    resize(640, 380);
}

CollectorLink *CollectorsDialog::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    if (items.isEmpty())
        return nullptr;
    const auto id = Fingerprint::fromString(items.first()->data(0, Qt::UserRole).toString());
    return id ? m_watch.link(*id) : nullptr;
}

void CollectorsDialog::refresh()
{
    const Fingerprint chosen = current() ? current()->id() : Fingerprint();
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        for (const auto &link : m_watch.links()) {
            QString state;
            switch (link->state()) {
            case CollectorLink::State::Looking:
                state = tr("looking...");
                break;
            case CollectorLink::State::Answering:
                state = link.get() == m_watch.current() ? tr("in use") : tr("answers");
                break;
            case CollectorLink::State::Silent:
                state = tr("does not answer");
                break;
            case CollectorLink::State::Removed:
                state = tr("has removed us");
                break;
            case CollectorLink::State::Refused:
                state = tr("does not know us");
                break;
            }
            const QString name = link->collector().isLocal
                                     ? tr("%1 (this computer)").arg(link->name())
                                     : link->name();
            auto *item = new QTreeWidgetItem(
                m_list, {name, link->place() ? link->place()->toString() : QString(), state});
            item->setData(0, Qt::UserRole, link->id().toString());
            item->setToolTip(0, name);
            item->setToolTip(2, link->error());
            if (link->id() == chosen)
                item->setSelected(true);
        }
        if (m_list->selectedItems().isEmpty() && m_list->topLevelItemCount() > 0)
            m_list->topLevelItem(0)->setSelected(true);
    }
    update();
}

void CollectorsDialog::update()
{
    const CollectorLink *link = current();
    const auto &links = m_watch.links();
    m_remove->setEnabled(link != nullptr);
    m_up->setEnabled(link && links.front().get() != link);
    m_down->setEnabled(link && links.back().get() != link);
    m_addresses->setEnabled(link != nullptr);
    const Fingerprint id = link ? link->id() : Fingerprint();
    if (id == m_addressesOf && m_addresses->hasFocus())
        return; // being typed
    m_addressesOf = id;
    QStringList places;
    if (link) {
        for (const HostPort &place : link->collector().byHand)
            places.append(place.toString());
    }
    m_addresses->setText(places.join(", "_L1));
}

void CollectorsDialog::change(const std::function<void(PairedList::Content &)> &change)
{
    QString error;
    say(m_watch.change(change, &error) ? QString() : error);
}

void CollectorsDialog::move(int by)
{
    const CollectorLink *link = current();
    if (!link)
        return;
    change([id = link->id(), by](PairedList::Content &content) {
        const KnownCollector *known = content.find(id);
        const qsizetype from = known ? known - content.collectors.constData() : -1;
        const qsizetype to = from + by;
        if (from >= 0 && to >= 0 && to < content.collectors.size())
            content.collectors.move(from, to);
    });
}

void CollectorsDialog::saveAddresses()
{
    if (!m_watch.link(m_addressesOf))
        return;
    QList<HostPort> places;
    const QStringList texts = m_addresses->text().split(u',');
    for (const QString &text : texts) {
        if (text.trimmed().isEmpty())
            continue;
        const auto place = HostPort::parse(text, m_paths.ports().collector);
        if (!place) {
            say(tr("\"%1\" is not an address, such as home, 192.0.2.7 or 192.0.2.7:47611.")
                    .arg(dialogs::shortName(this, text.trimmed())));
            return;
        }
        places.append(*place);
    }
    change([id = m_addressesOf, places](PairedList::Content &content) {
        if (KnownCollector *known = content.find(id))
            known->byHand = places;
    });
}

void CollectorsDialog::remove()
{
    const CollectorLink *link = current();
    if (!link)
        return;
    const Fingerprint id = link->id();
    QMessageBox question(
        QMessageBox::Question, tr("Remove collector"),
        tr("Remove \"%1\" from this computer?").arg(dialogs::shortName(this, link->name())),
        QMessageBox::Cancel, this);
    question.setObjectName(u"confirmRemove"_s);
    question.setTextFormat(Qt::PlainText);
    question.setInformativeText(tr("It gets nothing more from this computer, and what still waits "
                                   "for it is deleted. What it has already stays there."));
    auto *yes = question.addButton(tr("Remove"), QMessageBox::DestructiveRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() != yes)
        return;
    QString error;
    say(m_watch.forget(id, &error) ? QString() : error);
}

void CollectorsDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
