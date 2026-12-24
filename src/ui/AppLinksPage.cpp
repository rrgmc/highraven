#include "ui/AppLinksPage.h"

#include "dialogs/DialogParts.h"
#include "dialogs/PlainText.h"
#include "protocol/Json.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"
#include "ui/sessions/AccountsDialog.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kTemplateColumn = 3;

QString nameOf(const Account &account)
{
    return account.name.isEmpty() ? AppLinksPage::tr("(no name)") : account.name;
}

} // namespace

AppLinksPage::AppLinksPage(CollectorData &collector, const LinkTemplates &templates,
                           QWidget *parent)
    : QWidget(parent), m_data(collector), m_templates(templates)
{
    m_list = dialogs::makeList(this, u"linkAccounts"_s,
                               {tr("Account"), tr("Agent"), tr("Signed in on"), tr("Opens")});
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(kTemplateColumn, QHeaderView::Stretch);
    m_template = new QLineEdit(this);
    m_template->setObjectName(u"linkTemplate"_s);
    m_template->setPlaceholderText(tr("such as program://open/work/{link}"));
    m_template->setToolTip(tr("{link} becomes the link as it is, and {link_encoded} the link as a "
                              "part of a query, such as program://open?url={link_encoded}."));
    m_hint = dialogs::makeText(this, u"linkHint"_s);

    auto *label = new QLabel(tr("&Address to open:"), this);
    label->setBuddy(m_template);
    auto *row = new QHBoxLayout;
    row->addWidget(label);
    row->addWidget(m_template, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->addWidget(m_list, 1);
    layout->addWidget(m_hint);
    layout->addLayout(row);

    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &AppLinksPage::showCurrent);
    connect(m_template, &QLineEdit::textEdited, this, &AppLinksPage::take);
    connect(&collector, &CollectorData::reloaded, this, &AppLinksPage::load);
    say(tr("The accounts show when the collector answers."));
    showCurrent();
    load();
}

void AppLinksPage::load()
{
    if (!m_data.isLive())
        return; // reloaded() follows
    CollectorClient::cancel(m_reply);
    m_reply = m_data.client().get(u"/accounts"_s, {}, this, [this](const auto &answer) {
        if (answer.ok())
            showAccounts(fromJsonArray<Account>(answer.json.value("accounts"_L1).toArray()));
        else
            say(answer.isNotFound()
                    ? tr("This collector is of an older version, which does not list accounts.")
                    : answer.error);
    });
}

void AppLinksPage::showAccounts(const QList<Account> &accounts)
{
    const Account *before = current();
    const QString chosen = before ? before->id : QString();
    m_accounts = accounts;
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        QTreeWidgetItem *toChoose = nullptr;
        for (const Account &account : std::as_const(m_accounts)) {
            const QString text = m_templates.of(account.id);
            auto *item =
                new QTreeWidgetItem(m_list, {nameOf(account), texts::agent(account.agent),
                                             AccountsDialog::placesOf(account, u", "_s), text});
            item->setToolTip(2, dialogs::plainToolTip(AccountsDialog::placesOf(account, u"\n"_s)));
            if (!toChoose || account.id == chosen)
                toChoose = item;
        }
        if (toChoose)
            m_list->setCurrentItem(toChoose);
    }
    say(m_accounts.isEmpty() ? tr("None is known yet. An account shows with its next session.")
                             : QString());
    showCurrent();
}

const Account *AppLinksPage::current() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    const int row = items.isEmpty() ? -1 : m_list->indexOfTopLevelItem(items.first());
    return row >= 0 && row < m_accounts.size() ? &m_accounts.at(row) : nullptr;
}

void AppLinksPage::showCurrent()
{
    const Account *account = current();
    m_template->setEnabled(account);
    // Not while it is the same, so that the place of the cursor stays.
    const QString text = account ? m_templates.of(account->id) : QString();
    if (m_template->text().trimmed() != text)
        m_template->setText(text);
}

void AppLinksPage::take(const QString &text)
{
    const Account *account = current();
    if (!account)
        return;
    m_templates.set(account->id, text.trimmed());
    m_list->selectedItems().first()->setText(kTemplateColumn, text.trimmed());
}

QString AppLinksPage::problem()
{
    for (qsizetype i = 0; i < m_accounts.size(); ++i) {
        const Account &account = m_accounts.at(i);
        const QString text = m_templates.of(account.id);
        if (text.isEmpty() || LinkTemplates::isValid(text))
            continue;
        m_list->setCurrentItem(m_list->topLevelItem(int(i)));
        m_template->setFocus();
        return tr("The address for %1 cannot be opened. It must begin with the name of a "
                  "program's links and have {link} in it, such as program://open/work/{link}.")
            .arg(dialogs::shortName(this, nameOf(account)));
    }
    return {};
}

void AppLinksPage::say(const QString &hint)
{
    m_hint->setText(hint);
    m_hint->setVisible(!hint.isEmpty());
}

} // namespace highraven
