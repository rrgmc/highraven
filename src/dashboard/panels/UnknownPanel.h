#pragma once

#include "dashboard/panels/PanelType.h"

namespace highraven
{

// Stands for a type that this version does not have, from a dashboard made by a newer one. Its
// panels say so, and keep their settings.
class UnknownPanelType : public PanelType
{
public:
    explicit UnknownPanelType(const QString &id) : m_id(id) {}

    QString id() const override { return m_id; }
    QString name() const override;
    QString description() const override;
    QIcon icon() const override;
    PanelWidget *createWidget(QWidget *parent) const override;

private:
    QString m_id;
};

} // namespace highraven
