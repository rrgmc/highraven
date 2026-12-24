#pragma once

#include "protocol/Account.h"
#include "ui/data/CollectorClient.h"
#include "ui/data/LinkTemplates.h"

#include <QList>
#include <QPointer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QTreeWidget;

namespace highraven
{

class CollectorData;

// Part of the settings: which address each account's links to its app open. The collector has the
// accounts, and this computer the addresses.
class AppLinksPage : public QWidget
{
    Q_OBJECT

public:
    AppLinksPage(CollectorData &collector, const LinkTemplates &templates,
                 QWidget *parent = nullptr);

    const LinkTemplates &templates() const { return m_templates; }
    // What is wrong with them, and goes to that account; empty when nothing is.
    QString problem();

    // Also for pictures.
    void showAccounts(const QList<Account> &accounts);

private:
    void load();
    const Account *current() const;
    void showCurrent();
    void take(const QString &text);
    void say(const QString &hint);

    CollectorData &m_data;
    LinkTemplates m_templates;
    QList<Account> m_accounts;
    QPointer<PinnedReply> m_reply;
    QTreeWidget *m_list = nullptr;
    QLineEdit *m_template = nullptr;
    QLabel *m_hint = nullptr;
};

} // namespace highraven
