#pragma once

#include "dashboard/panels/PanelLook.h"
#include "look/Card.h"

class QLineEdit;

namespace highraven
{

class ColorChooser;
class SwitchBox;

// The fields for the title, the colors and the title bar of a panel.
class PanelLookForm : public CardForm
{
    Q_OBJECT

public:
    PanelLookForm(const PanelLook &look, QWidget *parent);

    PanelLook look() const; // the title trimmed

private:
    QLineEdit *m_title = nullptr;
    ColorChooser *m_color = nullptr;
    ColorChooser *m_background = nullptr;
    SwitchBox *m_hidesHeader = nullptr;
};

} // namespace highraven
