#pragma once

#include <QFrame>

class QHBoxLayout;
class QLabel;
class QPushButton;

namespace highraven
{

// A line across the top of a window for something that went wrong, until it is dismissed. Hidden
// while there is nothing to say.
class Banner : public QFrame
{
    Q_OBJECT

public:
    explicit Banner(QWidget *parent = nullptr);

    void say(const QString &text, const QString &details = {}); // the details are the tooltip
    QString text() const;
    // One at the end of the line, for what can be done about it.
    QPushButton *addButton(const QString &text);

signals:
    void dismissed(); // by the user

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QLabel *m_text = nullptr;
    QHBoxLayout *m_row = nullptr;
};

} // namespace highraven
