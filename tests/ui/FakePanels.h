#pragma once

#include "ui/layout/LayoutTree.h"
#include "ui/panels/PanelRegistry.h"

#include <QMenu>

namespace highraven
{

// A panel with one setting, "filter", for the tests of what is around panels.
class FakePanel : public PanelWidget
{
public:
    explicit FakePanel(QWidget *parent = nullptr) : PanelWidget(parent) { ++made; }

    void setSettings(const QJsonObject &settings) override
    {
        m_settings = settings;
        ++timesSet;
    }
    QJsonObject settings() const override { return m_settings; }
    QString counts() const override { return m_counts; }
    void addMenuActions(QMenu *menu) override { menu->addAction(QStringLiteral("Own command")); }

    // What a user does in it.
    void choose(const QString &filter)
    {
        m_settings.insert(QStringLiteral("filter"), filter);
        emit settingsChanged();
    }
    void save()
    {
        setSaved(m_settings);
        emit settingsChanged();
    }
    void count(const QString &counts)
    {
        m_counts = counts;
        emit countsChanged();
    }

    void setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick) override
    {
        ofDashboard = dashboard;
        ofToolbar = quick;
    }

    QJsonObject ofDashboard;
    QJsonObject ofToolbar;
    int timesSet = 0;
    static inline int made = 0;

private:
    QJsonObject m_settings;
    QString m_counts;
};

class FakePanelType : public PanelType
{
public:
    explicit FakePanelType(const QString &id) : m_id(id) {}

    QString id() const override { return m_id; }
    QString name() const override { return m_id.left(1).toUpper() + m_id.mid(1); }
    QString description() const override { return QStringLiteral("A test panel"); }
    QIcon icon() const override { return {}; }
    QString describe(const QJsonObject &settings) const override
    {
        return settings.value(QStringLiteral("filter")).toString();
    }
    QJsonObject defaultSettings() const override { return {{QStringLiteral("new"), true}}; }
    PanelWidget *createWidget(QWidget *parent) const override { return new FakePanel(parent); }

private:
    QString m_id;
};

// "alpha" and "beta".
inline void addFakePanels(PanelRegistry &registry)
{
    registry.add(std::make_unique<FakePanelType>(QStringLiteral("alpha")));
    registry.add(std::make_unique<FakePanelType>(QStringLiteral("beta")));
}

inline LayoutNode panelCell(const QString &id, const QString &type = QStringLiteral("alpha"))
{
    LayoutNode node;
    node.panel = Panel{id, type, QString(), {}, {}};
    return node;
}

inline LayoutNode splitOf(std::vector<LayoutNode> children, Qt::Orientation dir = Qt::Horizontal)
{
    LayoutNode node;
    node.kind = LayoutNode::Kind::Split;
    node.dir = dir;
    node.sizes.assign(children.size(), 1.0);
    node.children = std::move(children);
    return node;
}

} // namespace highraven
