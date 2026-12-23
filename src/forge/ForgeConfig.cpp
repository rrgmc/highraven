#include "forge/ForgeConfig.h"

#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The message names the entry, never what its token is.
struct WrongEntry {
    QString why;
};

QString textAt(const QJsonObject &json, QLatin1StringView key)
{
    const QJsonValue value = json.value(key);
    if (!value.isUndefined() && !value.isString())
        throw WrongEntry{u"\"%1\" is not a text"_s.arg(key)};
    return value.toString().trimmed();
}

QString hostOf(const QJsonObject &json)
{
    const QString host = textAt(json, "host"_L1).toLower();
    const QUrl url(u"https://"_s + host, QUrl::StrictMode);
    if (host.isEmpty() || !url.isValid() || url.authority() != host || !url.userInfo().isEmpty())
        throw WrongEntry{u"\"host\" is not a name such as \"github.com\""_s};
    return host;
}

ForgeKind kindOf(const QJsonObject &json)
{
    const QString kind = textAt(json, "kind"_L1);
    if (kind == toText(ForgeKind::GitHub))
        return ForgeKind::GitHub;
    if (kind == toText(ForgeKind::GitLab))
        return ForgeKind::GitLab;
    throw WrongEntry{u"\"kind\" is neither \"github\" nor \"gitlab\""_s};
}

QString usualApi(const QString &host, ForgeKind kind)
{
    if (kind == ForgeKind::GitLab)
        return u"https://%1/api/v4"_s.arg(host);
    return host == "github.com"_L1 ? u"https://api.github.com"_s : u"https://%1/api"_s.arg(host);
}

QString apiOf(const QJsonObject &json, const QString &host, ForgeKind kind)
{
    QString api = textAt(json, "api"_L1);
    while (api.endsWith(u'/'))
        api.chop(1);
    if (api.isEmpty())
        return usualApi(host, kind);
    const QUrl url(api, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() ||
        url.hasFragment() || (url.scheme() != "https"_L1 && url.scheme() != "http"_L1))
        throw WrongEntry{u"\"api\" is not an address such as \"https://gitlab.example/api/v4\""_s};
    return api;
}

QStringList ownersOf(const QJsonObject &json)
{
    const QJsonValue value = json.value("owners"_L1);
    if (value.isUndefined())
        return {};
    if (!value.isArray() || value.toArray().isEmpty())
        throw WrongEntry{u"\"owners\" is not a list of names: leave it out for the host's "
                         "fallback"_s};
    QStringList owners;
    const QJsonArray array = value.toArray();
    for (const auto &item : array) {
        QString owner = item.toString().trimmed();
        while (owner.startsWith(u'/'))
            owner.slice(1);
        while (owner.endsWith(u'/'))
            owner.chop(1);
        // Neither a line break, which could make one name look like two.
        if (owner.isEmpty() || owner.contains("//"_L1) || std::ranges::any_of(owner, [](QChar c) {
                return c.category() == QChar::Other_Control;
            }))
            throw WrongEntry{u"\"owners\" holds something that is not a name"_s};
        owners.append(owner);
    }
    return owners;
}

// A token goes into a header as it is, so it must not be able to end one.
QByteArray tokenOf(const QJsonObject &json)
{
    const QByteArray token = textAt(json, "token"_L1).toUtf8();
    if (token.isEmpty())
        throw WrongEntry{u"there is no \"token\""_s};
    if (!std::ranges::all_of(token, [](char c) { return c > ' ' && c < 0x7f; }))
        throw WrongEntry{u"the \"token\" has a space or an odd character in it"_s};
    return token;
}

ForgeEntry entryOf(const QJsonObject &json)
{
    static const QStringList known{u"host"_s, u"kind"_s, u"api"_s, u"owners"_s, u"token"_s};
    if (json.isEmpty())
        throw WrongEntry{u"it is not an object with a \"host\", a \"kind\" and a \"token\""_s};
    const QStringList keys = json.keys();
    for (const QString &key : keys) {
        // Without its name: someone could have put the token there.
        if (!known.contains(key)) {
            throw WrongEntry{
                u"it has a field besides \"host\", \"kind\", \"api\", \"owners\" and \"token\""_s};
        }
    }
    ForgeEntry entry;
    entry.host = hostOf(json);
    entry.kind = kindOf(json);
    entry.api = apiOf(json, entry.host, entry.kind);
    entry.owners = ownersOf(json);
    entry.token = tokenOf(json);
    return entry;
}

// Whether two entries of a host contradict each other, and how.
void requireClearChoice(const ForgeEntry &one, const ForgeEntry &other)
{
    if (one.host != other.host)
        return;
    if (one.kind != other.kind || one.api != other.api)
        throw WrongEntry{u"one host has one \"kind\" and one \"api\""_s};
    if (one.owners.isEmpty() && other.owners.isEmpty())
        throw WrongEntry{u"both are the host's fallback, without \"owners\""_s};
    for (const QString &owner : one.owners) {
        if (other.owners.contains(owner, Qt::CaseInsensitive))
            throw WrongEntry{u"both have the owner \"%1\""_s.arg(owner)};
    }
}

// How many segments of `path` the owner covers; 0 when it is not the owner's.
qsizetype coveredSegments(const QString &owner, const QString &path)
{
    if (!path.startsWith(owner, Qt::CaseInsensitive) || path.size() <= owner.size() ||
        path.at(owner.size()) != u'/')
        return 0;
    return owner.count(u'/') + 1;
}

} // namespace

QString toText(ForgeKind kind)
{
    return kind == ForgeKind::GitHub ? u"github"_s : u"gitlab"_s;
}

namespace
{

QString digestOf(const QByteArray &content)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(content, QCryptographicHash::Sha256).first(8).toHex());
}

} // namespace

QString ForgeEntry::name() const
{
    return u"%1 (%2)"_s.arg(host, owners.isEmpty() ? u"fallback"_s : owners.join(u", "_s));
}

QString ForgeEntry::id() const
{
    const QStringList parts{host, toText(kind), api, owners.join(u'\n')};
    return digestOf(parts.join(u'\n').toUtf8());
}

QString ForgeEntry::digest() const
{
    return digestOf(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}

bool ForgeEntry::goesWhere(const ForgeEntry &other) const
{
    return host == other.host && kind == other.kind && api == other.api;
}

bool ForgeEntry::hasUsualApi() const
{
    return api == usualApi(host, kind);
}

QJsonObject ForgeEntry::toJson() const
{
    QJsonObject json{{"host"_L1, host}, {"kind"_L1, toText(kind)}};
    if (!hasUsualApi())
        json.insert("api"_L1, api);
    if (!owners.isEmpty())
        json.insert("owners"_L1, QJsonArray::fromStringList(owners));
    json.insert("token"_L1, QString::fromLatin1(token));
    return json;
}

std::optional<ForgeEntry> ForgeEntry::fromJson(const QJsonObject &json, QString &error)
{
    try {
        return entryOf(json);
    } catch (const WrongEntry &wrong) {
        error = wrong.why;
        return std::nullopt;
    }
}

std::optional<ForgeConfig> ForgeConfig::fromJson(const QJsonValue &json, QString &error)
{
    ForgeConfig config;
    if (json.isUndefined() || json.isNull())
        return config;
    if (!json.isArray()) {
        error = u"\"forges\" is not a list"_s;
        return std::nullopt;
    }
    const QJsonArray array = json.toArray();
    for (const auto &item : array) {
        const qsizetype number = config.m_entries.size() + 1;
        QString why;
        const auto entry = ForgeEntry::fromJson(item.toObject(), why);
        if (!entry) {
            error = u"\"forges\", entry %1: %2"_s.arg(number).arg(why);
            return std::nullopt;
        }
        config.m_entries.append(*entry);
        for (qsizetype i = 0; i < number - 1; ++i) {
            try {
                requireClearChoice(config.m_entries.at(i), config.m_entries.constLast());
            } catch (const WrongEntry &wrong) {
                error = u"\"forges\", entries %1 and %2, for %3: %4"_s.arg(i + 1).arg(number).arg(
                    config.m_entries.constLast().host, wrong.why);
                return std::nullopt;
            }
        }
    }
    return config;
}

void ForgeConfig::markByOthers(const QSet<QString> &digests)
{
    for (ForgeEntry &entry : m_entries)
        entry.isByOther = digests.contains(entry.digest());
}

std::optional<int> ForgeConfig::choose(const QString &repo) const
{
    const qsizetype slash = repo.indexOf(u'/');
    if (slash <= 0 || slash + 1 == repo.size())
        return std::nullopt;
    const QString host = repo.first(slash).toLower();
    const QString path = repo.sliced(slash + 1);
    std::optional<int> best;
    qsizetype longest = -1;
    for (int i = 0; i < m_entries.size(); ++i) {
        const ForgeEntry &entry = m_entries.at(i);
        if (entry.host != host)
            continue;
        qsizetype covered = entry.owners.isEmpty() ? 0 : -1;
        for (const QString &owner : entry.owners) {
            if (const qsizetype segments = coveredSegments(owner, path); segments > 0)
                covered = std::max(covered, segments);
        }
        if (covered > longest) {
            longest = covered;
            best = i;
        }
    }
    return best;
}

} // namespace highraven
