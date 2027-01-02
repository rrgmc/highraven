#pragma once

#include "mirante/dashboard/Dashboard.h"
#include "mirante/dashboard/DashboardRules.h"
#include "mirante/dashboard/layout/LayoutTree.h"
#include "mirante/dashboard/panels/PanelRegistry.h"

#include <QDir>

namespace highraven
{

// A panel with one setting, "filter", for the tests of what is around panels.
class FakePanel : public mirante::PanelWidget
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

    // What a user does in it.
    void choose(const QString &filter)
    {
        m_settings.insert(QStringLiteral("filter"), filter);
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

class FakePanelType : public mirante::PanelType
{
public:
    explicit FakePanelType(const QString &id) : m_id(id) {}

    QString id() const override { return m_id; }
    QString name() const override { return m_id.left(1).toUpper() + m_id.mid(1); }
    QString description() const override { return QStringLiteral("A test panel"); }
    QIcon icon() const override { return {}; }
    QJsonObject defaultSettings() const override { return {{QStringLiteral("new"), true}}; }
    mirante::PanelWidget *createWidget(QWidget *parent) const override
    {
        return new FakePanel(parent);
    }

private:
    QString m_id;
};

// "alpha" and "beta".
inline void addFakePanels(mirante::PanelRegistry &registry)
{
    registry.add(std::make_unique<FakePanelType>(QStringLiteral("alpha")));
    registry.add(std::make_unique<FakePanelType>(QStringLiteral("beta")));
}

// Rules that do something. An earlier version had "was" for "is", in the filter of a dashboard and
// in the settings of a panel. The setting "follows" has the ID of another panel.
class FakeRules : public mirante::DashboardRules
{
public:
    void convert(mirante::Dashboard &dashboard) const override
    {
        rename(dashboard.filter);
        mirante::layout::forEachPanel(dashboard.layout,
                                      [](mirante::Panel &panel) { rename(panel.settings); });
    }
    void changeIds(mirante::Panel &panel, const QHash<QString, QString> &given) const override
    {
        const QString key = QStringLiteral("follows");
        const auto id = given.constFind(panel.settings.value(key).toString());
        if (id != given.cend())
            panel.settings.insert(key, *id);
    }

private:
    static void rename(QJsonObject &json)
    {
        if (const QJsonValue old = json.take(QLatin1StringView("was")); !old.isUndefined())
            json.insert(QLatin1StringView("is"), old);
    }
};

inline const mirante::DashboardRules &fakeRules()
{
    static const FakeRules rules;
    return rules;
}

// Makes the folder of a store, as an app does.
inline bool makeFakeFolder(const QString &folder, QString *)
{
    return QDir().mkpath(folder);
}

inline mirante::LayoutNode panelCell(const QString &id,
                                     const QString &type = QStringLiteral("alpha"))
{
    mirante::LayoutNode node;
    node.panel = mirante::Panel{id, type, QString(), {}, {}};
    return node;
}

inline mirante::LayoutNode splitOf(std::vector<mirante::LayoutNode> children,
                                   Qt::Orientation dir = Qt::Horizontal)
{
    mirante::LayoutNode node;
    node.kind = mirante::LayoutNode::Kind::Split;
    node.dir = dir;
    node.sizes.assign(children.size(), 1.0);
    node.children = std::move(children);
    return node;
}

} // namespace highraven
