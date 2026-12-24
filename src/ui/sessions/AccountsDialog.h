#pragma once

#include "protocol/Account.h"
#include "ui/data/CollectorData.h"

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTimer>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace highraven
{

// The accounts that the collector's sessions run under, with where each is signed in, to give them
// names. It follows the collector, also in what another computer changes meanwhile. On a secondary
// it only shows them, and says where they are named.
class AccountsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AccountsDialog(CollectorData &collector, QWidget *parent = nullptr);

    // Where it is signed in: "laptop: ~/.claude-work", and the next.
    static QString placesOf(const Account &account, const QString &between);

    // Also for pictures.
    void showAccounts(const QList<Account> &accounts);

private:
    void load();
    const Account *current() const;
    void showCurrent();
    void update();
    void save();
    void say(const QString &text);

    CollectorData &m_data;
    QList<Account> m_accounts;
    bool m_isLoaded = false;
    QPointer<PinnedReply> m_reply;
    QTimer m_refresh;
    QTreeWidget *m_list = nullptr;
    QLabel *m_hint = nullptr;
    QLineEdit *m_name = nullptr;
    QPushButton *m_save = nullptr;
    QLabel *m_problem = nullptr;
    QLabel *m_copied = nullptr; // why no name can be changed
};

} // namespace highraven
