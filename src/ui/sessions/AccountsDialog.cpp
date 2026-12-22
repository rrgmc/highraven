#include "ui/sessions/AccountsDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/PlainText.h"
#include "protocol/Json.h"
#include "ui/data/Texts.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// Sessions change all the time, and seldom their accounts.
constexpr auto kRefresh = 500ms;

QString placesOf(const Account &account, const QString &between)
{
    QStringList places;
    for (const Account::Place &place : account.places) {
        places << (place.place.isEmpty() ? place.machine
                                         : AccountsDialog::tr("%1: %2", "a machine and a folder")
                                               .arg(place.machine, place.place));
    }
    return places.join(between);
}

} // namespace

AccountsDialog::AccountsDialog(CollectorData &collector, QWidget *parent)
    : QDialog(parent), m_data(collector)
{
    setObjectName(u"accountsDialog"_s);
    setWindowTitle(tr("Accounts"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("The accounts that your sessions run under, and where each is signed in. Every "
           "dashboard of this collector shows the names. Two accounts with one name are shown as "
           "one."));
    m_list = dialogs::makeList(this, u"accounts"_s, {tr("Name"), tr("Agent"), tr("Signed in on")});
    m_list->setTextElideMode(Qt::ElideRight);
    // The long one gives way, not the first.
    m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_hint = dialogs::makeText(this, u"hint"_s);
    m_name = new QLineEdit(this);
    m_name->setObjectName(u"name"_s);
    m_name->setMaxLength(64);
    m_name->setPlaceholderText(tr("such as work"));
    m_save = new QPushButton(tr("Save"), this);
    m_save->setObjectName(u"save"_s);
    m_save->setAutoDefault(false);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    m_copied = dialogs::makeText(this, u"copied"_s);
    m_copied->hide();

    auto *label = new QLabel(tr("&Name:"), this);
    label->setBuddy(m_name);
    auto *row = new QHBoxLayout;
    row->addWidget(label);
    row->addWidget(m_name, 1);
    row->addWidget(m_save);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false); // Enter is for the field
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_hint);
    layout->addLayout(row);
    layout->addWidget(m_copied);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, [this] {
        say({});
        showCurrent();
    });
    connect(m_name, &QLineEdit::textChanged, this, &AccountsDialog::update);
    connect(m_name, &QLineEdit::returnPressed, m_save, &QPushButton::click);
    connect(m_save, &QPushButton::clicked, this, &AccountsDialog::save);
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(kRefresh);
    connect(&m_refresh, &QTimer::timeout, this, &AccountsDialog::load);
    const auto refreshSoon = [this] {
        if (!m_refresh.isActive())
            m_refresh.start();
    };
    connect(&collector, &CollectorData::sessionsChanged, this, refreshSoon);
    connect(&collector, &CollectorData::reloaded, this, refreshSoon);
    connect(&collector, &CollectorData::stateChanged, this, &AccountsDialog::update);
    connect(&collector, &CollectorData::copiedFromChanged, this, &AccountsDialog::update);
    showCurrent();
    load();
    resize(560, 340);
}

void AccountsDialog::load()
{
    if (!m_data.isLive())
        return; // reloaded() follows
    CollectorClient::cancel(m_reply);
    m_reply = m_data.client().get(u"/accounts"_s, {}, this, [this](const auto &answer) {
        if (answer.ok())
            showAccounts(fromJsonArray<Account>(answer.json.value("accounts"_L1).toArray()));
        else
            say(answer.isNotFound()
                    ? tr("This collector is of an older version, which cannot name accounts.")
                    : answer.error);
    });
}

void AccountsDialog::showAccounts(const QList<Account> &accounts)
{
    const bool isFirst = !std::exchange(m_isLoaded, true);
    if (!isFirst && accounts == m_accounts)
        return;
    const Account *before = current();
    const QString chosen = before ? before->id : QString();
    // A name that is being typed stays, whatever came meanwhile.
    const bool isTyping = before && m_name->text().trimmed() != before->name;
    m_accounts = accounts;
    bool isSame = false;
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        QTreeWidgetItem *toChoose = nullptr;
        for (const Account &account : std::as_const(m_accounts)) {
            auto *item = new QTreeWidgetItem(
                m_list, {account.name.isEmpty() ? tr("(no name)") : account.name,
                         texts::agent(account.agent), placesOf(account, u", "_s)});
            item->setToolTip(2, dialogs::plainToolTip(placesOf(account, u"\n"_s)));
            isSame = isSame || account.id == chosen;
            // The first one that wants a name, unless one was chosen.
            if (chosen.isEmpty() ? !toChoose && account.name.isEmpty() : account.id == chosen)
                toChoose = item;
        }
        if (!toChoose)
            toChoose = m_list->topLevelItem(0);
        if (toChoose)
            m_list->setCurrentItem(toChoose);
    }
    if (isTyping && isSame)
        update();
    else
        showCurrent();
}

const Account *AccountsDialog::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_accounts.size() ? &m_accounts.at(row) : nullptr;
}

void AccountsDialog::showCurrent()
{
    const Account *account = current();
    {
        const QSignalBlocker quiet(m_name);
        m_name->setText(account ? account->name : QString());
    }
    const bool isEmpty = m_isLoaded && m_accounts.isEmpty();
    m_hint->setText(isEmpty ? tr("None is known yet. Each computer's collector has to be of this "
                                 "version, and an account shows with its next session.")
                            : QString());
    m_hint->setVisible(isEmpty);
    update();
    dialogs::fit(this);
}

void AccountsDialog::update()
{
    const Account *account = current();
    const bool canChange = account && m_data.canChangeSettings();
    m_name->setEnabled(canChange);
    m_save->setEnabled(canChange && m_name->text().trimmed() != account->name);
    if (m_copied->text() != m_data.whyCopied() || m_copied->isVisible() != m_data.isCopy()) {
        m_copied->setText(m_data.whyCopied());
        m_copied->setVisible(m_data.isCopy());
        dialogs::fit(this);
    }
}

void AccountsDialog::save()
{
    const Account *account = current();
    if (!account || !m_save->isEnabled())
        return;
    m_data.setAccountName(account->id, m_name->text().trimmed(),
                          [self = QPointer(this)](const CollectorClient::Answer &answer) {
                              if (!self)
                                  return;
                              self->say(answer.error);
                              if (answer.ok())
                                  self->load();
                          });
}

void AccountsDialog::say(const QString &text)
{
    m_problem->setText(text);
    m_problem->setVisible(!text.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
