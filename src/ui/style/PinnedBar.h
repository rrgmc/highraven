#pragma once

#include <QWidget>

namespace highraven
{

// A line in the color of a selection across the top of a panel that is pinned to what it shows,
// with a button that unpins it. Hidden until it is shown.
class PinnedBar : public QWidget
{
    Q_OBJECT

public:
    PinnedBar(const QString &text, const QString &toolTip, QWidget *parent);

signals:
    void unpinned();

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace highraven
