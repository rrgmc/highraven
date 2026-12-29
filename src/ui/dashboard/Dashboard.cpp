#include "ui/dashboard/Dashboard.h"

#include "ui/data/OldSettings.h"
#include "ui/data/PanelSettings.h"

#include <QColor>
#include <QCoreApplication>
#include <QHash>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>

#include <utility>

namespace highraven
{

namespace
{

constexpr int version = 1;

const QString VersionKey = QStringLiteral("version");
const QString IdKey = QStringLiteral("id");
const QString NameKey = QStringLiteral("name");
const QString ColorKey = QStringLiteral("colour");
const QString OrderKey = QStringLiteral("order");
const QString FilterKey = QStringLiteral("filter");
const QString LayoutKey = QStringLiteral("layout");

QString tr(const char *text)
{
    return QCoreApplication::translate("Dashboard", text);
}

} // namespace

QString newId()
{
    // 80 bits, in letters and digits that a file system that ignores case keeps apart.
    static const QString digits = QStringLiteral("0123456789abcdefghjkmnpqrstvwxyz");
    QString id;
    for (int i = 0; i < 16; ++i)
        id += digits.at(QRandomGenerator::system()->bounded(32));
    return id;
}

QJsonObject dashboardToJson(const Dashboard &dashboard)
{
    QJsonObject json = dashboard.extra;
    json.insert(VersionKey, version);
    json.insert(IdKey, dashboard.id);
    json.insert(NameKey, dashboard.name);
    if (!dashboard.color.isEmpty())
        json.insert(ColorKey, dashboard.color);
    json.insert(OrderKey, dashboard.order);
    if (!dashboard.filter.isEmpty())
        json.insert(FilterKey, dashboard.filter);
    json.insert(LayoutKey, layoutToJson(dashboard.layout));
    return json;
}

std::optional<Dashboard> dashboardFromJson(const QByteArray &json, QString *error)
{
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return std::nullopt;
    };
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(parseError.errorString());
    const QJsonObject object = document.object();
    if (!object.value(LayoutKey).isObject())
        return fail(tr("It is not a dashboard."));
    if (object.value(VersionKey).toInt(version) > version)
        return fail(tr("A newer version of High Raven made it."));

    Dashboard dashboard;
    dashboard.id = object.value(IdKey).toString();
    dashboard.name = object.value(NameKey).toString().trimmed();
    if (dashboard.name.isEmpty())
        dashboard.name = tr("Dashboard");
    const QColor color = QColor::fromString(object.value(ColorKey).toString());
    if (color.isValid())
        dashboard.color = color.name();
    dashboard.order = object.value(OrderKey).toInt();
    dashboard.filter = withOneStatus(object.value(FilterKey).toObject());
    dashboard.layout = layout::normalize(layoutFromJson(object.value(LayoutKey).toObject()));
    dashboard.extra = object;
    for (const QString &key :
         {VersionKey, IdKey, NameKey, ColorKey, OrderKey, FilterKey, LayoutKey})
        dashboard.extra.remove(key);

    QSet<QString> seen;
    layout::forEachPanel(dashboard.layout, [&seen](Panel &panel) {
        if (panel.id.isEmpty() || seen.contains(panel.id))
            panel.id = newId();
        seen.insert(panel.id);
        panel.settings = panelWithOneStatus(panel.settings);
    });
    return dashboard;
}

Dashboard withNewIds(Dashboard dashboard)
{
    dashboard.id = newId();
    QHash<QString, QString> given;
    layout::forEachPanel(dashboard.layout, [&given](Panel &panel) {
        const QString id = newId();
        given.insert(std::exchange(panel.id, id), id);
    });
    // Those that go by another panel go by its copy.
    layout::forEachPanel(dashboard.layout, [&given](Panel &panel) {
        const auto change = [&panel, &given](QLatin1StringView key) {
            const auto id = given.constFind(panel.settings.value(key).toString());
            if (id != given.cend())
                panel.settings.insert(key, *id);
        };
        change(kFilterFromKey);
        if (panel.type == kSessionDetailsType)
            change(kListKey);
    });
    return dashboard;
}

} // namespace highraven
