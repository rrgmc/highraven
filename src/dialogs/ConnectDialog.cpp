#include "dialogs/ConnectDialog.h"

#include "dialogs/DialogParts.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTreeWidget>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

ConnectDialog::ConnectDialog(const AppPaths &paths, QWidget *parent)
    : QDialog(parent), m_pairer(paths)
{
    setObjectName(u"connectDialog"_s);
    setWindowTitle(tr("Connect to a collector"));

    auto *choosing = new QWidget(this);
    m_list = dialogs::makeList(choosing, u"collectors"_s, {tr("Collector"), tr("Pairing")});
    m_hint = dialogs::makeText(choosing, u"hint"_s);
    m_address = new QLineEdit(choosing);
    m_address->setObjectName(u"address"_s);
    m_address->setPlaceholderText(tr("a name, or 192.0.2.7"));
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("Or its &address:"), m_address);
    auto *first = new QVBoxLayout(choosing);
    first->setContentsMargins(0, 0, 0, 0);
    first->addWidget(dialogs::makeText(
        choosing, u"intro"_s,
        tr("On the collector's computer, choose Pair a Machine. Then pick that collector here.")));
    first->addWidget(m_list, 1);
    first->addWidget(m_hint);
    first->addLayout(form);

    auto *comparing = new QWidget(this);
    m_question = dialogs::makeText(comparing, u"question"_s);
    m_number = dialogs::makeNumber(comparing);
    m_state = dialogs::makeText(comparing, u"state"_s);
    auto *second = new QVBoxLayout(comparing);
    second->setContentsMargins(0, 0, 0, 0);
    second->addWidget(m_question);
    second->addStretch(1);
    second->addWidget(m_number);
    second->addStretch(1);
    second->addWidget(m_state);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(choosing);
    m_pages->addWidget(comparing);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_cancel = buttons->button(QDialogButtonBox::Cancel);
    m_cancel->setObjectName(u"cancel"_s);
    m_next = buttons->addButton(tr("Connect"), QDialogButtonBox::AcceptRole);
    m_next->setObjectName(u"next"_s);
    m_next->setDefault(true);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &ConnectDialog::next);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (chosen())
            m_address->clear(); // one of the two is meant
        update();
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &ConnectDialog::next);
    connect(m_address, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (!text.isEmpty())
            m_list->clearSelection();
        update();
    });
    connect(&m_pairer, &CollectorPairer::found, this, &ConnectDialog::showFound);
    connect(&m_pairer, &CollectorPairer::numberReady, this, &ConnectDialog::showNumber);
    connect(&m_pairer, &CollectorPairer::allowed, this, [this] {
        m_state->setText(m_step == Step::Waiting
                             ? tr("Allowed. Finishing...")
                             : tr("It was allowed there. Now it needs your answer here."));
    });
    connect(&m_pairer, &CollectorPairer::paired, this, [this](const KnownCollector &collector) {
        m_collector = collector;
        accept();
    });
    connect(&m_pairer, &CollectorPairer::failed, this, [this](const QString &why) {
        setStep(Step::Choosing);
        say(why);
    });
    // One whose user opens pairing only now shows up by itself.
    m_again.setSingleShot(true);
    m_again.setInterval(3s);
    connect(&m_again, &QTimer::timeout, &m_pairer, &CollectorPairer::seek);

    setStep(Step::Choosing);
    resize(460, 360);
}

void ConnectDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!m_hasSought && !event->spontaneous()) {
        m_hasSought = true;
        m_pairer.seek();
    }
}

void ConnectDialog::done(int result)
{
    m_again.stop();
    if (result != Accepted)
        m_pairer.cancel();
    QDialog::done(result);
}

const CollectorPairer::Candidate *ConnectDialog::chosen() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_candidates.size() ? &m_candidates.at(row) : nullptr;
}

void ConnectDialog::showFound(const QList<CollectorPairer::Candidate> &candidates,
                              const QString &error)
{
    const Fingerprint before = chosen() ? chosen()->id : Fingerprint();
    const bool isFirst = m_candidates.isEmpty();
    m_candidates = candidates;
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        for (const CollectorPairer::Candidate &one : candidates) {
            const QString state =
                one.isPaired ? one.isOpen ? tr("open, paired before") : tr("paired already")
                : one.isOpen ? tr("open")
                             : tr("not open");
            auto *item = new QTreeWidgetItem(m_list, {one.name, state});
            item->setToolTip(0, one.name);
            QStringList places;
            for (const HostPort &place : one.places)
                places.append(place.toString());
            item->setToolTip(1, places.join(u'\n'));
            if (one.id == before)
                item->setSelected(true);
        }
        // What the user most likely came for.
        if (isFirst && m_address->text().isEmpty() && !candidates.isEmpty() &&
            candidates.first().isOpen && !candidates.first().isPaired)
            m_list->topLevelItem(0)->setSelected(true);
    }
    if (m_step == Step::Choosing) {
        if (!error.isEmpty())
            m_hint->setText(tr("Cannot look for collectors: %1").arg(error));
        else if (candidates.isEmpty())
            m_hint->setText(tr("None found yet. A firewall or another network may be in between: "
                               "then type the address."));
        else
            m_hint->setText(tr("Still looking for others."));
        if (m_hasSought)
            m_again.start();
    }
    update();
    dialogs::fit(this);
}

void ConnectDialog::showNumber(const QString &number, const QString &collectorName)
{
    m_question->setText(tr("\"%1\" must show the same number. Does it?")
                            .arg(dialogs::shortName(this, collectorName)));
    m_number->setText(number);
    m_state->clear();
    setStep(Step::Comparing);
}

void ConnectDialog::setStep(Step step)
{
    m_step = step;
    const bool isChoosing = step == Step::Choosing || step == Step::Connecting;
    m_pages->setCurrentIndex(isChoosing ? 0 : 1);
    m_next->setText(isChoosing ? tr("Connect") : tr("The Numbers Match"));
    m_cancel->setText(step == Step::Comparing ? tr("They Differ") : tr("Cancel"));
    if (step == Step::Choosing && m_hasSought)
        m_again.start();
    else
        m_again.stop();
    if (step == Step::Connecting)
        m_hint->setText(tr("Connecting..."));
    else if (step == Step::Choosing)
        m_hint->setText(tr("Looking for collectors..."));
    // Enter must not be a yes to a number that nobody read.
    m_next->setDefault(isChoosing);
    if (step == Step::Comparing)
        m_cancel->setFocus();
    say({});
    update();
}

void ConnectDialog::next()
{
    if (m_step == Step::Choosing) {
        if (const CollectorPairer::Candidate *candidate = chosen()) {
            const CollectorPairer::Candidate picked = *candidate;
            setStep(Step::Connecting);
            m_pairer.connectTo(picked);
        } else if (!m_address->text().trimmed().isEmpty()) {
            setStep(Step::Connecting);
            if (!m_pairer.connectTo(m_address->text())) {
                setStep(Step::Choosing);
                say(tr("That is not an address, such as home, 192.0.2.7 or 192.0.2.7:47611."));
            }
        }
    } else if (m_step == Step::Comparing) {
        setStep(Step::Waiting);
        m_state->setText(tr("Waiting for the answer on the collector's side..."));
        m_pairer.confirm();
    }
}

void ConnectDialog::update()
{
    const bool isChoosing = m_step == Step::Choosing;
    m_list->setEnabled(isChoosing);
    m_address->setEnabled(isChoosing);
    m_next->setEnabled(isChoosing ? chosen() || !m_address->text().trimmed().isEmpty()
                                  : m_step == Step::Comparing);
}

void ConnectDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
