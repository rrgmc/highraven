#pragma once

#include "ui/data/CollectorData.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace highraven
{

// Copies the categories of another paired collector to the one that is shown: their names and
// colours, once. Those whose name is there already stay as they are (docs/design.md, "What the
// collectors share").
class CopyCategoriesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CopyCategoriesDialog(CollectorData &collector, QWidget *parent = nullptr);

    // Whether there is another collector to copy from.
    static bool isPossible(CollectorData &collector);

private:
    void load();
    void showCategories(const Categories &categories);
    void copyNext();
    void say(const QString &problem);
    bool hasAlready(const Category &category) const;

    CollectorData &m_data;
    const QString m_to;     // the ID of the collector that is shown
    Categories m_from;      // of the other one
    QList<Category> m_left; // still to be copied
    QPointer<PinnedReply> m_reply;
    bool m_isCopying = false;

    QComboBox *m_collectors = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_problem = nullptr;
    QPushButton *m_copy = nullptr;
};

} // namespace highraven
