#include "collector/ForgeSettings.h"

#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "platform/core/PrivateWrite.h"

#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kForges = "forges"_L1;

ForgeEntry entryOf(const QJsonObject &json)
{
    QString why;
    const auto entry = ForgeEntry::fromJson(json, why);
    if (!entry)
        throw RequestError(RequestError::Kind::Invalid, why);
    return *entry;
}

qsizetype indexOf(const QList<ForgeEntry> &entries, const QString &id)
{
    const auto it =
        std::ranges::find_if(entries, [&id](const auto &one) { return one.id() == id; });
    if (it == entries.end())
        throw RequestError(RequestError::Kind::NotFound, u"there is no such token any more"_s);
    return it - entries.begin();
}

} // namespace

ForgeSettings::ForgeSettings(const AppPaths &paths, ForgePoller &poller)
    : m_paths(paths), m_poller(poller)
{
}

QList<ForgeToken> ForgeSettings::tokens() const
{
    return m_poller.tokens();
}

QJsonArray ForgeSettings::copies() const
{
    // What the file says now, as the poller uses it.
    QString error;
    const auto file = CollectorConfig::read(m_paths, error);
    const auto config =
        file ? ForgeConfig::fromJson(file->value(kForges), error) : std::optional<ForgeConfig>();
    if (!config) {
        qWarning("cannot give the tokens: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Conflict,
                           u"the collector's config.json has a mistake in it, which has to be put "
                           "right there first: the collector's log names it"_s);
    }
    QJsonArray entries;
    for (const ForgeEntry &entry : config->entries())
        entries.append(entry.toJson());
    return entries;
}

void ForgeSettings::add(const QJsonObject &json)
{
    const ForgeEntry entry = entryOf(json);
    edit([&entry](QJsonArray &array, const QList<ForgeEntry> &) {
        array.append(entry.toJson());
        return entry.id();
    });
}

void ForgeSettings::change(const QString &id, const QJsonObject &json)
{
    edit([&id, &json](QJsonArray &array, const QList<ForgeEntry> &entries) {
        const qsizetype index = indexOf(entries, id);
        const ForgeEntry &before = entries.at(index);
        const bool keepsToken = !json.contains("token"_L1);
        QJsonObject whole = json;
        if (keepsToken)
            whole.insert("token"_L1, QString::fromLatin1(before.token));
        const ForgeEntry entry = entryOf(whole);
        if (keepsToken &&
            (entry.host != before.host || entry.kind != before.kind || entry.api != before.api)) {
            throw RequestError(RequestError::Kind::Invalid,
                               u"another host or address needs the \"token\" again"_s);
        }
        array.replace(index, entry.toJson());
        return entry.id();
    });
}

void ForgeSettings::remove(const QString &id)
{
    edit([&id](QJsonArray &array, const QList<ForgeEntry> &entries) {
        array.removeAt(indexOf(entries, id));
        return QString();
    });
}

void ForgeSettings::edit(const Edit &edit)
{
    // What the file says now counts: it can have been edited by hand since the start.
    QString error;
    auto file = CollectorConfig::read(m_paths, error);
    const auto before =
        file ? ForgeConfig::fromJson(file->value(kForges), error) : std::optional<ForgeConfig>();
    if (!before) {
        // The message can hold paths of this machine.
        qWarning("cannot change the tokens: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Conflict,
                           u"the collector's config.json has a mistake in it, which has to be put "
                           "right there first: the collector's log names it"_s);
    }
    QJsonArray array = file->value(kForges).toArray();
    const QString tryNow = edit(array, before->entries());
    const auto after = ForgeConfig::fromJson(array, error);
    if (!after)
        throw RequestError(RequestError::Kind::Conflict, error);

    if (array.isEmpty())
        file->remove(kForges);
    else
        file->insert(kForges, array);
    if (!writePrivateFile(m_paths.configFile(App::Collector), QJsonDocument(*file).toJson(),
                          &error)) {
        qWarning("cannot change the tokens: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Failed,
                           u"the collector cannot write its config.json"_s);
    }
    m_poller.setConfig(*after, tryNow);
}

} // namespace highraven
