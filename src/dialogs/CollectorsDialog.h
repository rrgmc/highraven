#pragma once

#include "paired/CollectorWatch.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace highraven
{

// The collectors that this computer is paired with, the preferred one first: their order, the
// addresses that discovery cannot find, connecting to one more, and taking one off. Reporter and
// the UI share the list, so a change counts for both.
class CollectorsDialog : public QDialog
{
    Q_OBJECT

public:
    CollectorsDialog(CollectorWatch &watch, const AppPaths &paths, QWidget *parent = nullptr);

private:
    void refresh();
    void update();
    CollectorLink *current() const;
    void move(int by);
    void remove();
    void saveAddresses();
    void change(const std::function<void(PairedList::Content &)> &change);
    void say(const QString &problem);

    CollectorWatch &m_watch;
    const AppPaths m_paths;
    QTreeWidget *m_list = nullptr;
    QLineEdit *m_addresses = nullptr;
    Fingerprint m_addressesOf; // the one whose addresses the field shows
    QLabel *m_problem = nullptr;
    QPushButton *m_up = nullptr;
    QPushButton *m_down = nullptr;
    QPushButton *m_remove = nullptr;
};

} // namespace highraven
