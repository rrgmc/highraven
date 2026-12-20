#pragma once

#include <QAbstractButton>

namespace highraven
{

// A value of a filter's field. Each click goes on from "any" to "only this" to "not this". Painted
// here, since no native control has three such states, and Qt's check boxes in a list are misplaced
// on macOS 27.
class ValueChip : public QAbstractButton
{
    Q_OBJECT

public:
    enum class Choice { Any, Only, Not };

    // `value` is what the filter holds, `text` what the user reads.
    ValueChip(const QString &value, const QString &text, QWidget *parent = nullptr);

    QString value() const { return m_value; }
    Choice choice() const { return m_choice; }
    void setChoice(Choice choice);
    // A dot of it before the text, where the mark of a choice goes.
    void setDot(const QColor &colour);
    // Nothing has this value any more.
    void setGone(bool isGone);
    bool isGone() const { return m_isGone; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void choiceChanged();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void describe();

    QString m_value;
    Choice m_choice = Choice::Any;
    QColor m_dot;
    bool m_isGone = false;
};

} // namespace highraven
