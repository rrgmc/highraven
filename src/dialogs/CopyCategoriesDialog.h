#pragma once

#include "paired/CollectorWatch.h"
#include "protocol/Category.h"
#include "secure/PinnedClient.h"

#include <QDialog>
#include <QPointer>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace highraven
{

// Copies the categories of another paired collector to the one of this computer: their names and
// colours, once. Those whose name is there already stay as they are (docs/design.md, "What
// "separate" means in use").
class CopyCategoriesDialog : public QDialog
{
    Q_OBJECT

public:
    // `client` is the one of this computer's collector, named `name`, which has the categories
    // `own`, and may go first.
    CopyCategoriesDialog(PinnedClient *client, const AppPaths &paths, const QString &name,
                         const QList<Category> &own, QWidget *parent = nullptr);
    ~CopyCategoriesDialog() override;

    // Whether this computer is paired with another collector to copy from.
    static bool isPossible(const AppPaths &paths);

private:
    CollectorLink *chosen() const;
    void load();
    void showCategories(const QList<Category> &categories);
    void copyNext();
    void failed(const QString &problem);
    void say(const QString &problem);
    bool hasAlready(const Category &category) const;

    const QPointer<PinnedClient> m_client;
    QList<Category> m_own;
    CollectorWatch m_watch; // finds the others, also where their address has changed
    QList<Category> m_from; // of the other one
    QList<Category> m_left; // still to be copied
    QPointer<PinnedReply> m_reply;
    bool m_isLoaded = false;
    bool m_isCopying = false;

    QComboBox *m_collectors = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_copy = nullptr;
};

} // namespace highraven
