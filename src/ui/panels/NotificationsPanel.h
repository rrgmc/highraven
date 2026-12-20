#pragma once

#include "ui/panels/ActivityPanel.h"

namespace highraven
{

// The notices that the collector sent, newest first, whichever computer showed them. A double click
// opens the session.
class NotificationsPanel : public ActivityPanel
{
    Q_OBJECT

public:
    explicit NotificationsPanel(const PanelServices &services, QWidget *parent = nullptr);

protected:
    Message emptyMessage() const override;
};

} // namespace highraven
