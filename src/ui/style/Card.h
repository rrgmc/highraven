#pragma once

#include <QColor>
#include <QWidget>

class QBoxLayout;
class QLabel;
class QVBoxLayout;

namespace highraven
{

// A rounded surface that stands out from the window, for what belongs together.
class Card : public QWidget
{
    Q_OBJECT

public:
    explicit Card(QWidget *parent = nullptr);

    // Tinted with a colour, for what asks for attention. An invalid one takes it away.
    void setTint(const QColor &colour);

    // The surface, and a thin line on it.
    static QColor fillOf(const QPalette &palette);
    static QColor lineOf(const QPalette &palette);
    // The heading of a section, above its card.
    static QLabel *makeHeading(const QString &text, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor m_tint;
};

// A thin line between the parts of a card, or above the buttons of a dialog.
class Hairline : public QWidget
{
    Q_OBJECT

public:
    explicit Hairline(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// A form in a card: a name and its field in each row, with a line between them. Where it is narrow
// the name goes above the field.
class CardForm : public Card
{
    Q_OBJECT

public:
    explicit CardForm(QWidget *parent = nullptr);

    // Gives the label of the name.
    QLabel *addRow(const QString &name, QWidget *field);
    void addRow(QWidget *whole);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void addLine();

    QVBoxLayout *m_column;
    QList<QBoxLayout *> m_rows; // those with a name
};

} // namespace highraven
