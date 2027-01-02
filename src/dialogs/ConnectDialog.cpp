#include "dialogs/ConnectDialog.h"

#include "dialogs/DialogParts.h"
#include "mirante/look/PlainText.h"
#include "paired/SecondaryRequest.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTreeWidget>

#include <utility>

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
    m_secondary = new QCheckBox(tr("&Work without it too"), choosing);
    m_secondary->setObjectName(u"secondary"_s);
    m_secondary->hide();
    m_secondaryNote = dialogs::makeText(choosing, u"secondaryNote"_s);
    m_secondaryNote->hide();
    auto *first = new QVBoxLayout(choosing);
    first->setContentsMargins(0, 0, 0, 0);
    first->addWidget(dialogs::makeText(
        choosing, u"intro"_s,
        tr("On the collector's computer, choose Pair a Machine. Then pick that collector here.")));
    first->addWidget(m_list, 1);
    first->addWidget(m_hint);
    first->addLayout(form);
    first->addWidget(m_secondary);
    first->addWidget(m_secondaryNote);

    auto *comparing = new QWidget(this);
    m_question = dialogs::makeText(comparing, u"question"_s);
    m_number = dialogs::makeNumber(comparing);
    m_state = dialogs::makeText(comparing, u"state"_s);
    m_asking = dialogs::makeText(comparing, u"asking"_s);
    m_asking->hide();
    auto *second = new QVBoxLayout(comparing);
    second->setContentsMargins(0, 0, 0, 0);
    second->addWidget(m_question);
    second->addWidget(m_asking);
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
    connect(&m_pairer, &CollectorPairer::paired, this, &ConnectDialog::finish);
    // What the user wants, which a collector that cannot be copied from keeps unticked.
    connect(m_secondary, &QCheckBox::toggled, this, [this](bool isChecked) {
        m_wantsSecondary = isChecked;
        showSecondaryNote();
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

void ConnectDialog::offerSecondary(SecondaryOffer offer)
{
    m_offer = std::move(offer);
    m_secondary->setVisible(bool(m_offer.become));
    showSecondaryNote();
}

// docs/one-app.md, "Becoming a secondary": what it means, in a line or two. Not for a secondary,
// which is never copied from ("A secondary for other computers").
void ConnectDialog::showSecondaryNote()
{
    const CollectorPairer::Candidate *candidate = chosen();
    const QString primary = candidate ? candidate->secondaryOf : QString();
    QString note;
    if (!primary.isEmpty()) {
        note =
            tr("Not for \"%1\", a secondary of \"%2\": a secondary is never copied from. "
               "Connect to \"%2\" for that.")
                .arg(dialogs::shortName(this, candidate->name), dialogs::shortName(this, primary));
    } else {
        note = tr("This computer gets a collector of its own, a secondary, for when that one "
                  "cannot be reached. It copies that one's settings, with the tokens for "
                  "GitHub and GitLab, and its owner says yes to that there.");
        if (m_offer.wasUsed && m_wantsSecondary)
            note += u' ' + tr("The settings of this computer's collector are replaced by that "
                              "one's: sessions keep their category where it has one of the same "
                              "name.");
    }
    {
        const QSignalBlocker quiet(m_secondary);
        m_secondary->setChecked(m_wantsSecondary && primary.isEmpty());
    }
    m_secondary->setEnabled(m_step == Step::Choosing && primary.isEmpty());
    const bool isShown = bool(m_offer.become);
    if (note == m_secondaryNote->text() && isShown == !m_secondaryNote->isHidden())
        return;
    m_secondaryNote->setText(note);
    m_secondaryNote->setVisible(isShown);
    dialogs::fit(this);
}

// After the pairing, its tokens stored: a secondary too, when that was asked for.
void ConnectDialog::finish(const KnownCollector &collector)
{
    m_collector = collector;
    if (!m_asksSecondary || collector.isLocal || !m_offer.become) {
        accept();
        return;
    }
    const QString name = dialogs::shortName(this, collector.name);
    if (collector.collectorToken.isEmpty()) {
        // Its owner said no, or it is a secondary itself, of which an address that was typed says
        // nothing before: such a one pairs as any collector, and gives no token. It says which.
        setStep(Step::Done);
        m_state->setText(tr("Paired with \"%1\". Asking it about the secondary...").arg(name));
        auto *ask = new CopiedFromAsk(collector, 10s, this);
        connect(ask, &CopiedFromAsk::answered, this,
                [this, ask, name](CopiedFrom what, const QString &why) {
                    ask->deleteLater();
                    m_state->setText(
                        what == CopiedFrom::Secondary
                            ? tr("Paired with \"%1\" as with any collector. %2 So this computer's "
                                 "collector stays as it was.")
                                  .arg(name, why)
                            : tr("Paired with \"%1\", but its owner did not let this computer "
                                 "work as a secondary. To ask again, choose Secondary on the page "
                                 "Collector of the settings.")
                                  .arg(name));
                    dialogs::fit(this);
                });
        return;
    }
    if (const QString problem = m_offer.become(collector); !problem.isEmpty()) {
        setStep(Step::Done);
        m_state->setText(tr("Paired with \"%1\", which lets this computer work as a secondary, "
                            "but it is not one: %2")
                             .arg(name, problem));
        return;
    }
    accept();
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
    if (m_step == Step::Done)
        result = Accepted; // it is paired, whatever closes it
    else if (result != Accepted)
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
    const auto before = chosen() ? *chosen() : CollectorPairer::Candidate();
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
            // docs/one-app.md, "A secondary for other computers".
            const QString name = one.secondaryOf.isEmpty()
                                     ? one.name
                                     : tr("%1, secondary of %2").arg(one.name, one.secondaryOf);
            auto *item = new QTreeWidgetItem(m_list, {name, state});
            item->setToolTip(0, mirante::plainToolTip(name));
            QStringList places;
            for (const HostPort &place : one.places)
                places.append(place.toString());
            item->setToolTip(1, mirante::plainToolTip(places.join(u'\n')));
            // By its name too: a false answer can have the same fingerprint.
            if (one.id == before.id && one.name == before.name)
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
    m_asking->setText(tr("It is asked to let this computer work as its secondary too: its owner "
                         "ticks that beside Allow."));
    m_asking->setVisible(m_asksSecondary);
    setStep(Step::Comparing);
}

void ConnectDialog::setStep(Step step)
{
    m_step = step;
    const bool isChoosing = step == Step::Choosing || step == Step::Connecting;
    m_pages->setCurrentIndex(isChoosing ? 0 : 1);
    m_next->setText(isChoosing ? tr("Connect") : tr("The Numbers Match"));
    m_next->setVisible(step != Step::Done);
    m_cancel->setText(step == Step::Comparing ? tr("They Differ")
                      : step == Step::Done    ? tr("Close")
                                              : tr("Cancel"));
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
    if (step == Step::Comparing || step == Step::Done)
        m_cancel->setFocus();
    if (step == Step::Done)
        m_cancel->setDefault(true);
    say({});
    update();
}

void ConnectDialog::next()
{
    if (m_step == Step::Choosing) {
        // Never of a secondary: the tick is off then.
        m_asksSecondary = m_offer.become && m_secondary->isChecked();
        m_pairer.setAsksSecondary(m_asksSecondary);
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
    showSecondaryNote();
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
