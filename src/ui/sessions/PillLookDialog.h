#pragma once

#include "protocol/PillLook.h"
#include "ui/data/SessionListModel.h"

#include <QDialog>

class QLineEdit;
class QPushButton;
class QRadioButton;

namespace highraven
{

class PartsWidget;

// The look of the pill of one agent, project, machine or account (docs/pills.md): its icon, and its
// full name, a short text or neither, with the pill as it will be.
class PillLookDialog : public QDialog
{
    Q_OBJECT

public:
    PillLookDialog(const SessionField &field, const PillLook &look, QWidget *parent = nullptr);

    // What was chosen.
    PillLook look() const;

private:
    void chooseIcon();
    void setIcon(const QString &icon);
    void update();

    SessionField m_field;
    QString m_icon;
    PartsWidget *m_preview = nullptr;
    QPushButton *m_choose = nullptr;
    QPushButton *m_ownIcon = nullptr;
    QRadioButton *m_showsName = nullptr;
    QRadioButton *m_showsText = nullptr;
    QRadioButton *m_showsIcon = nullptr;
    QLineEdit *m_text = nullptr;
    QPushButton *m_ok = nullptr;
};

} // namespace highraven
