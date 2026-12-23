#pragma once

#include "ui/panels/PanelLook.h"

#include <QDialog>

namespace highraven
{

class PanelLookForm;

// The title and the colour of a panel that has nothing else to set.
class PanelDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PanelDialog(const PanelLook &look, QWidget *parent = nullptr);

    PanelLook look() const;

private:
    PanelLookForm *m_form = nullptr;
};

} // namespace highraven
