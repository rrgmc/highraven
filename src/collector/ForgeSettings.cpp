#include "collector/ForgeSettings.h"

#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "forge/HostGuard.h"
#include "platform/core/PrivateWrite.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kForges = "forges"_L1;

// Through the API alone: whoever writes the file by hand knows why.
constexpr qsizetype kMaxEntries = 100;
constexpr qsizetype kMaxEntry = 32 * 1024; // of JSON

ForgeEntry entryOf(const QJsonObject &json)
{
    if (QJsonDocument(json).toJson(QJsonDocument::Compact).size() > kMaxEntry)
        throw RequestError(RequestError::Kind::Invalid, u"it is too long for a token"_s);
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

// Marks an entry that another computer adds, or refuses it. `known` are those of before.
void takeFromOther(ForgeEntry &entry, const QList<ForgeEntry> &known)
{
    // Where the collector's own user sends a token, another may go too.
    const auto goesThere = [&entry](const ForgeEntry &one) {
        return !one.isByOther && one.goesWhere(entry);
    };
    if (std::ranges::any_of(known, goesThere))
        return;
    for (const QUrl &url : {QUrl(u"https://"_s + entry.host), QUrl(entry.api)}) {
        if (isOffLimits(url)) {
            throw RequestError(
                RequestError::Kind::Invalid,
                u"\"%1\" is an address of the collector's own computer, or one that only it can "
                "reach: a token for it can only be added on that computer"_s.arg(url.host()));
        }
    }
    entry.isByOther = true;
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

ForgeConfig ForgeSettings::read() const
{
    // What the file says now, as the poller uses it.
    QString error;
    const auto file = CollectorConfig::read(m_paths, error);
    auto config =
        file ? ForgeConfig::fromJson(file->value(kForges), error) : std::optional<ForgeConfig>();
    if (!config) {
        qWarning("cannot give the tokens: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Conflict,
                           u"the collector's config.json has a mistake in it, which has to be put "
                           "right there first: the collector's log names it"_s);
    }
    config->markByOthers(m_poller.byOthers());
    return *config;
}

QJsonArray ForgeSettings::copies() const
{
    QJsonArray entries;
    const ForgeConfig config = read();
    for (const ForgeEntry &entry : config.entries())
        entries.append(entry.toJson());
    return entries;
}

QJsonArray ForgeSettings::placesOfOthers() const
{
    QJsonArray places;
    const ForgeConfig config = read();
    for (qsizetype i = 0; i < config.entries().size(); ++i) {
        if (config.entries().at(i).isByOther)
            places.append(i);
    }
    return places;
}

void ForgeSettings::add(const QJsonObject &json, bool isFromOther)
{
    ForgeEntry entry = entryOf(json);
    edit([&entry, isFromOther](QJsonArray &array, const QList<ForgeEntry> &entries) {
        if (entries.size() >= kMaxEntries) {
            throw RequestError(
                RequestError::Kind::Conflict,
                u"there are %1 tokens already: remove one first"_s.arg(entries.size()));
        }
        if (isFromOther)
            takeFromOther(entry, entries);
        array.append(entry.toJson());
        return entry;
    });
}

void ForgeSettings::change(const QString &id, const QJsonObject &json, bool isFromOther)
{
    edit([&id, &json, isFromOther](QJsonArray &array, const QList<ForgeEntry> &entries) {
        const qsizetype index = indexOf(entries, id);
        const ForgeEntry &before = entries.at(index);
        const bool keepsToken = !json.contains("token"_L1);
        QJsonObject whole = json;
        if (keepsToken)
            whole.insert("token"_L1, QString::fromLatin1(before.token));
        ForgeEntry entry = entryOf(whole);
        if (keepsToken && !entry.goesWhere(before)) {
            throw RequestError(RequestError::Kind::Invalid,
                               u"another host or address needs the \"token\" again"_s);
        }
        if (isFromOther)
            takeFromOther(entry, entries);
        array.replace(index, entry.toJson());
        return entry;
    });
}

void ForgeSettings::remove(const QString &id)
{
    edit([&id](QJsonArray &array, const QList<ForgeEntry> &entries) {
        array.removeAt(indexOf(entries, id));
        return std::nullopt;
    });
}

void ForgeSettings::edit(const Edit &edit)
{
    // What the file says now counts: it can have been edited by hand since the start.
    QString error;
    auto file = CollectorConfig::read(m_paths, error);
    auto before =
        file ? ForgeConfig::fromJson(file->value(kForges), error) : std::optional<ForgeConfig>();
    if (!before) {
        // The message can hold paths of this machine.
        qWarning("cannot change the tokens: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Conflict,
                           u"the collector's config.json has a mistake in it, which has to be put "
                           "right there first: the collector's log names it"_s);
    }
    QJsonArray array = file->value(kForges).toArray();
    before->markByOthers(m_poller.byOthers());
    const std::optional<ForgeEntry> edited = edit(array, before->entries());
    const auto after = ForgeConfig::fromJson(array, error);
    if (!after)
        throw RequestError(RequestError::Kind::Conflict, error);

    // Before the file has them, so that none is ever there without its mark.
    QSet<QString> byOthers;
    for (const ForgeEntry &entry : before->entries()) {
        if (entry.isByOther)
            byOthers.insert(entry.digest());
    }
    if (edited && edited->isByOther)
        byOthers.insert(edited->digest());
    else if (edited)
        byOthers.remove(edited->digest());
    m_poller.setByOthers(byOthers);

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
    m_poller.setConfig(*after, edited ? edited->id() : QString());
}

} // namespace highraven
