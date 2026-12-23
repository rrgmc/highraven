#pragma once

#include "ui/QuickFilters.h"
#include "ui/style/Icons.h"

#include <QToolBar>

class QLineEdit;
class QMainWindow;
class QTimer;

namespace highraven
{

class CollectorData;

// The row under a window's tabs: the commands used most, the quick filters, and the search over
// the sessions (docs/design.md, "The toolbar"). Every window has one. Their search is the program's
// one (CollectorData::search()), so what is typed in one shows in all.
//
// Where there is little room, the quick filters go without their names, then the search gets
// shorter, and then the commands go without theirs.
class AppToolBar : public QToolBar
{
    Q_OBJECT

public:
    AppToolBar(CollectorData &data, QMainWindow *window, ToolBarLook look = systemToolBarLook());

    // Another command, after those it has and before the quick filters.
    void addCommand(QAction *action);
    QLineEdit *searchField() const { return m_field; }
    QSize sizeHint() const override; // with every name, whatever it shows now
    // "Search Sessions", with the key for finding: shows the row and puts the cursor in the field.
    QAction *searchAction() const { return m_find; }

signals:
    // The search was asked for while the row was hidden.
    void showRequested();

protected:
    bool event(QEvent *event) override;

private:
    void insert(QAction *action);
    void fit();
    // Of everything but the search.
    int widthWith(bool hasCommandNames, QuickFilters::Names names) const;
    QAction *command(const QString &text, const QString &name, icons::Icon icon);
    void search();
    void showSearch();

    CollectorData &m_data;
    const ToolBarLook m_look;
    QuickFilters *m_filters = nullptr;
    QLineEdit *m_field = nullptr;
    QAction *m_end = nullptr; // where the commands end
    QAction *m_find = nullptr;
    QTimer *m_typing = nullptr;
};

} // namespace highraven
