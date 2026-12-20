#pragma once

#include <QToolButton>

namespace highraven
{

// A command of a window, such as "Archive": a button with an outline, or filled with the accent
// colour for the one that is wanted most. It can have a menu, as any tool button.
class CommandButton : public QToolButton
{
    Q_OBJECT

public:
    enum class Kind { Plain, Primary };

    explicit CommandButton(Kind kind, QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    const Kind m_kind;
};

} // namespace highraven
