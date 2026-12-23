#pragma once

#include "ui/panels/PanelLook.h"
#include "ui/style/Card.h"

class QLineEdit;

namespace highraven
{

class ColourChooser;

// The fields for the title and the colour of a panel.
class PanelLookForm : public CardForm
{
    Q_OBJECT

public:
    PanelLookForm(const PanelLook &look, QWidget *parent);

    PanelLook look() const; // the title trimmed

private:
    QLineEdit *m_title = nullptr;
    ColourChooser *m_colour = nullptr;
};

} // namespace highraven
