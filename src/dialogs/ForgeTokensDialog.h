#pragma once

#include "protocol/ForgeToken.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTimer>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace highraven
{

// The tokens with which a collector asks GitHub and GitLab, and whether each works, with Add, Edit
// and Remove. The collector keeps them and never gives one back, so none is ever shown. A secondary
// copies them from its primary, and then only shows them (docs/one-app.md, "What is copied").
class ForgeTokensDialog : public QDialog
{
    Q_OBJECT

public:
    // `client` has the UI's token or the owner's, and may go first.
    ForgeTokensDialog(PinnedClient *client, const QString &collector, QWidget *parent = nullptr);
    ~ForgeTokensDialog() override;

    // Also for pictures and tests.
    void showTokens(const QList<ForgeToken> &tokens);
    // The collector is a secondary that copies them from the primary with this name, so they are
    // changed there. Asked of the collector as the dialog shows.
    void showCopiedFrom(const QString &primary);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void ask(const QByteArray &method, const QByteArray &path);
    void askRole();
    const ForgeToken *current() const;
    void edit(const ForgeToken &token); // one without an ID is added
    void remove();
    void update();
    void say(const QString &problem);

    const QPointer<PinnedClient> m_client;
    QList<ForgeToken> m_tokens;
    QTimer m_refresh;
    QTreeWidget *m_list = nullptr;
    QLabel *m_problem = nullptr;
    QLabel *m_copied = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_edit = nullptr;
    QPushButton *m_remove = nullptr;
    bool m_isKnown = false; // the collector has told its tokens
    bool m_isCopy = false;  // of a secondary
};

} // namespace highraven
