#pragma once

#include <QIcon>
#include <QWidget>

class QVBoxLayout;

namespace highraven
{

// An icon, a title and a few lines of text in the middle of an area with nothing else to show, with
// room for buttons under them. In a small area the icon goes first.
class MessageView : public QWidget
{
    Q_OBJECT

public:
    MessageView(const QIcon &icon, const QString &title, const QString &text,
                QWidget *parent = nullptr);

    // Under the text.
    void addWidget(QWidget *widget);

    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void fit();

    QWidget *m_icon = nullptr;
    QWidget *m_column = nullptr;
    QVBoxLayout *m_layout = nullptr;
};

} // namespace highraven
