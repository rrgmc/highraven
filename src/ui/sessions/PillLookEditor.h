#pragma once

#include "protocol/PillLook.h"

#include <QWidget>

class QLineEdit;
class QPushButton;
class QRadioButton;

namespace highraven
{

// The look of one pill (docs/pills.md): its icon, and its full name, a short text or neither.
class PillLookEditor : public QWidget
{
    Q_OBJECT

public:
    explicit PillLookEditor(QWidget *parent = nullptr);

    void setLook(const PillLook &look);
    // What was chosen. A short text that says nothing is the full name.
    PillLook look() const;

signals:
    void changed(); // by the user

private:
    void chooseIcon();
    void setIcon(const QString &icon);

    QString m_icon;
    QPushButton *m_ownIcon = nullptr;
    QRadioButton *m_showsName = nullptr;
    QRadioButton *m_showsText = nullptr;
    QRadioButton *m_showsIcon = nullptr;
    QLineEdit *m_text = nullptr;
};

} // namespace highraven
