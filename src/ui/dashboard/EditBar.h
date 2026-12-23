#pragma once

#include <QWidget>

class QHBoxLayout;

namespace highraven
{

// The bar above a dashboard whose layout is being edited, in the accent colour, so that nobody
// has to wonder. It says so, and has the buttons for it.
class EditBar : public QWidget
{
    Q_OBJECT

public:
    explicit EditBar(QWidget *parent = nullptr);

    // For the buttons, after the text.
    QHBoxLayout *row() const { return m_row; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QHBoxLayout *m_row = nullptr;
};

} // namespace highraven
