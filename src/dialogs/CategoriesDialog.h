#pragma once

#include "platform/core/AppPaths.h"
#include "protocol/Category.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QPointer>
#include <QTimer>

class QLabel;
class QListWidget;
class QPushButton;

namespace highraven
{

// All categories of a collector: make one, rename or colour it, put them in order, delete one, or
// copy those of another collector. A page of the collector's settings. It asks again while it
// shows, so it also has what another computer changes meanwhile. A secondary copies them from its
// primary, and then only shows them (docs/one-app.md, "What is copied").
class CategoriesDialog : public QDialog
{
    Q_OBJECT

public:
    // `client` has the owner's token or the UI's, and may go first. The other collectors to copy
    // from are the paired ones of `paths`.
    CategoriesDialog(PinnedClient *client, const AppPaths &paths, const QString &collector,
                     QWidget *parent = nullptr);
    ~CategoriesDialog() override;

    // Also for pictures and tests.
    void showCategories(const QList<Category> &categories);
    // The collector is a secondary that copies them from the primary with this name, so they are
    // changed there. Asked of the collector as the dialog shows.
    void showCopiedFrom(const QString &primary);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body = {});
    void askRole();
    void update();
    const Category *current() const;
    void edit(const Category &category); // one without an ID is added
    void remove();
    void move(int by);
    void copy();
    void say(const QString &problem);

    const QPointer<PinnedClient> m_client;
    const AppPaths m_paths;
    const QString m_collector;
    QList<Category> m_categories;
    QTimer m_refresh;
    int m_asked = 0; // an answer to a question before the last one is old
    bool m_isKnown = false;
    bool m_isListProblem = false; // the problem shown is of asking for them, not of a change
    bool m_isCopy = false;        // of a secondary
    QListWidget *m_list = nullptr;
    QPushButton *m_new = nullptr;
    QPushButton *m_edit = nullptr;
    QPushButton *m_delete = nullptr;
    QPushButton *m_up = nullptr;
    QPushButton *m_down = nullptr;
    QPushButton *m_copy = nullptr; // from another collector
    QLabel *m_problem = nullptr;
    QLabel *m_copied = nullptr; // why nothing can be changed
};

} // namespace highraven
