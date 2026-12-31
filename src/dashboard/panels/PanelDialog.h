#pragma once

#include "dashboard/panels/PanelLook.h"

#include <QDialog>

namespace highraven
{

class PanelLookForm;

// The title and the color of a panel, for one that has next to nothing else to set.
class PanelDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PanelDialog(const PanelLook &look, QWidget *parent = nullptr);

    PanelLook look() const;
    // For a row of the panel's own, under the title and the color.
    PanelLookForm *form() const { return m_form; }

private:
    PanelLookForm *m_form = nullptr;
};

} // namespace highraven
