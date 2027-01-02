#pragma once

#include "mirante/look/PopupFrame.h"

#include <QSize>

namespace mirante
{
class PanelType;
class PanelWidget;
} // namespace mirante

namespace highraven
{

// A panel under a button, for a look without giving it a place on a dashboard. A click outside of
// it closes it, and so does another one on the button.
class PanelPopup : public mirante::PopupFrame
{
    Q_OBJECT

public:
    // With the panel's default settings and no filter.
    PanelPopup(const mirante::PanelType &type, QWidget *button);

    mirante::PanelWidget *panel() const { return m_panel; }
    // As large as that, where the screen has the room. At the top of the window while the button is
    // hidden, as a menu can open it too.
    void openWith(QSize size);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void setDown(bool isDown);

    QWidget *m_button;
    mirante::PanelWidget *m_panel = nullptr;
};

} // namespace highraven
