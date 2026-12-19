#pragma once

#include "protocol/ForgeToken.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QList>
#include <QPointer>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace highraven
{

// Adds a token for GitHub or GitLab to a collector, or changes one. It stays open until the
// collector has taken it.
class ForgeTokenDialog : public QDialog
{
    Q_OBJECT

public:
    // `token` is the one to change, or one without an ID to add. `all` has those of the collector.
    ForgeTokenDialog(PinnedClient *client, const ForgeToken &token, const QList<ForgeToken> &all,
                     QWidget *parent = nullptr);
    ~ForgeTokenDialog() override;

signals:
    void saved(const QList<highraven::ForgeToken> &tokens); // all that the collector has now

protected:
    void showEvent(QShowEvent *event) override;

private:
    ForgeToken entered() const;
    QString mistake() const; // in what was entered, or empty
    void changeKind();
    void createOne();
    void save();
    void say(const QString &problem);

    const QPointer<PinnedClient> m_client;
    const ForgeToken m_before;
    const QList<ForgeToken> m_all;
    QComboBox *m_kind = nullptr;
    QLineEdit *m_host = nullptr;
    QLineEdit *m_owners = nullptr;
    QLineEdit *m_token = nullptr;
    QLineEdit *m_api = nullptr;
    QLabel *m_rights = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_save = nullptr;
};

} // namespace highraven
