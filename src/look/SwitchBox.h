#pragma once

#include <QCheckBox>

namespace highraven
{

// A check box drawn as a switch: its text on the left, and the switch at the right end. A click
// anywhere on it counts.
class SwitchBox : public QCheckBox
{
    Q_OBJECT

public:
    explicit SwitchBox(const QString &text, QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    bool hitButton(const QPoint &position) const override { return rect().contains(position); }
    void paintEvent(QPaintEvent *event) override;
};

} // namespace highraven
