#pragma once

#include <QLabel>

namespace highraven
{

// A line across the top of a panel or a window that says something about what is under it. Hidden
// until it is shown.
class NoteBar : public QLabel
{
    Q_OBJECT

public:
    NoteBar(int sideMargin, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace highraven
