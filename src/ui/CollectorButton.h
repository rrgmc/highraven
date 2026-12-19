#pragma once

#include <QToolButton>

namespace highraven
{

class CollectorData;

// Which collector the window shows and whether it answers, with the menu to choose another
// (docs/design.md, "Finding and preferring"). One in every window that shows a dashboard.
class CollectorButton : public QToolButton
{
    Q_OBJECT

public:
    explicit CollectorButton(CollectorData &collector, QWidget *parent = nullptr);

private:
    void refresh();
    void fillMenu();
    QString stateText() const;

    CollectorData &m_data;
};

} // namespace highraven
