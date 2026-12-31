#pragma once

#include "dashboard/panels/PanelType.h"

namespace highraven
{

// A panel that shows only an icon and a few lines of text, and keeps its settings as they are.
class MessagePanel : public PanelWidget
{
    Q_OBJECT

public:
    MessagePanel(const QIcon &icon, const QString &title, const QString &text,
                 QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override { m_settings = settings; }
    QJsonObject settings() const override { return m_settings; }

private:
    QJsonObject m_settings;
};

} // namespace highraven
