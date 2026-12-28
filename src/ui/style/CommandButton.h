#pragma once

#include <QToolButton>

namespace highraven
{

// A command of a window, such as "Archive": a button with an outline, or filled with the accent
// color for the one that is wanted most. It can have a menu, as any tool button.
class CommandButton : public QToolButton
{
    Q_OBJECT

public:
    enum class Kind { Plain, Primary };

    explicit CommandButton(Kind kind, QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

    // The part that opens the menu beside the command, empty without one. The button's own, as that
    // of the macOS style is too narrow for the arrow.
    QRect menuPart() const;

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    const Kind m_kind;
};

} // namespace highraven
