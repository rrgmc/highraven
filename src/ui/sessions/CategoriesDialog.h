#pragma once

#include "ui/data/CollectorData.h"

#include <QDialog>

class QLabel;
class QListWidget;
class QPushButton;

namespace highraven
{

// All categories: make one, rename or colour it, put them in order, delete one. It follows the
// collector, so it also shows what another computer changes meanwhile. On a secondary it only shows
// them, and says where they are changed.
class CategoriesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CategoriesDialog(CollectorData &collector, QWidget *parent = nullptr);

private:
    void refresh();
    void update();
    const Category *current() const;
    void edit();
    void remove();
    void move(int by);
    CollectorData::Done answered();

    CollectorData &m_data;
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
