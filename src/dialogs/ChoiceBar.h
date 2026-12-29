#pragma once

#include <QWidget>

class QButtonGroup;
class QHBoxLayout;

namespace highraven
{

// One choice of a few, with all of them side by side in one field. For names that are short enough
// to be seen at once; a combo box is for more. The parts are radio buttons, so the arrow keys and
// screen readers treat them as such.
class ChoiceBar : public QWidget
{
    Q_OBJECT

public:
    explicit ChoiceBar(QWidget *parent = nullptr);

    // The first one is chosen until setCurrent(). `value` is 0 or more.
    void addChoice(const QString &text, int value);
    int current() const;
    void setCurrent(int value);

signals:
    // By the user or by setCurrent().
    void currentChanged(int value);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QButtonGroup *m_choices;
    QHBoxLayout *m_row;
};

} // namespace highraven
