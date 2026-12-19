#include "paired/PairedList.h"

#include "platform/core/PrivateFiles.h"
#include "secure/PrivateStore.h"
#include "secure/ShownName.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSysInfo>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kVersion = 1;
// For a change of another program, which takes some milliseconds.
constexpr int kLockWait = 5000;

std::optional<HostPort> placeFrom(const QJsonValue &value)
{
    return HostPort::parse(value.toString(), 0);
}

QJsonObject toJson(const KnownCollector &collector)
{
    QJsonObject json{{"fingerprint"_L1, collector.id.toString()},
                     {"name"_L1, collector.name},
                     {"reporter_token"_L1, QString::fromLatin1(collector.reporterToken)},
                     {"ui_token"_L1, QString::fromLatin1(collector.uiToken)}};
    if (collector.isLocal)
        json.insert("local"_L1, true);
    if (collector.last)
        json.insert("address"_L1, collector.last->toString());
    if (!collector.byHand.isEmpty()) {
        QJsonArray places;
        for (const HostPort &place : collector.byHand)
            places.append(place.toString());
        json.insert("addresses_by_hand"_L1, places);
    }
    return json;
}

std::optional<KnownCollector> collectorFrom(const QJsonObject &json)
{
    KnownCollector collector;
    const auto id = Fingerprint::fromString(json.value("fingerprint"_L1).toString());
    collector.reporterToken = json.value("reporter_token"_L1).toString().toLatin1();
    collector.uiToken = json.value("ui_token"_L1).toString().toLatin1();
    if (!id || collector.reporterToken.isEmpty() || collector.uiToken.isEmpty())
        return std::nullopt;
    collector.id = *id;
    collector.name = toShownName(json.value("name"_L1).toString());
    collector.isLocal = json.value("local"_L1).toBool();
    collector.last = placeFrom(json.value("address"_L1));
    const QJsonArray places = json.value("addresses_by_hand"_L1).toArray();
    for (const auto &value : places) {
        if (const auto place = placeFrom(value))
            collector.byHand.append(*place);
    }
    return collector;
}

} // namespace

const KnownCollector *PairedList::Content::find(const Fingerprint &id) const
{
    const auto it = std::ranges::find(collectors, id, &KnownCollector::id);
    return it == collectors.end() ? nullptr : &*it;
}

KnownCollector *PairedList::Content::find(const Fingerprint &id)
{
    const auto it = std::ranges::find(collectors, id, &KnownCollector::id);
    return it == collectors.end() ? nullptr : &*it;
}

void PairedList::Content::add(const KnownCollector &collector)
{
    declined.removeAll(collector.id);
    if (KnownCollector *known = find(collector.id)) {
        const QList<HostPort> byHand = known->byHand;
        *known = collector;
        for (const HostPort &place : byHand) {
            if (!known->byHand.contains(place))
                known->byHand.append(place);
        }
        return;
    }
    auto before = collectors.end();
    if (!collector.isLocal)
        before = std::ranges::find_if(collectors, &KnownCollector::isLocal);
    collectors.insert(before, collector);
}

bool PairedList::Content::remove(const Fingerprint &id)
{
    const KnownCollector *known = find(id);
    if (!known)
        return false;
    if (known->isLocal)
        declined.append(id);
    collectors.removeIf([&id](const KnownCollector &one) { return one.id == id; });
    return true;
}

std::optional<PairedList::Content> PairedList::load(QString *error) const
{
    if (!QFileInfo::exists(m_path))
        return Content();
    const auto data = readPrivate(m_path, error);
    if (!data)
        return std::nullopt;
    const QJsonDocument document = QJsonDocument::fromJson(*data);
    const int version = document["version"_L1].toInt();
    if (version != kVersion) {
        *error = version > kVersion
                     ? u"%1 is from a newer High Raven"_s.arg(m_path)
                     : u"%1 is damaged. Without it, this computer has to pair again"_s.arg(m_path);
        return std::nullopt;
    }
    Content content;
    const QJsonArray collectors = document["collectors"_L1].toArray();
    for (const auto &value : collectors) {
        const auto collector = collectorFrom(value.toObject());
        if (!collector) {
            *error = u"%1 has a damaged entry"_s.arg(m_path);
            return std::nullopt;
        }
        content.collectors.append(*collector);
    }
    const QJsonArray declined = document["declined"_L1].toArray();
    for (const auto &value : declined) {
        if (const auto id = Fingerprint::fromString(value.toString()))
            content.declined.append(*id);
    }
    return content;
}

bool PairedList::change(const std::function<void(Content &)> &change, QString *error) const
{
    if (!ensurePrivateFolder(QFileInfo(m_path).absolutePath(), error))
        return false;
    QLockFile lock(m_path + u".lock"_s);
    if (!lock.tryLock(kLockWait)) {
        *error = u"%1 is in use by another program"_s.arg(m_path);
        return false;
    }
    auto content = load(error);
    if (!content)
        return false;
    const Content before = *content;
    change(*content);
    if (*content == before)
        return true;
    QJsonArray collectors;
    for (const KnownCollector &collector : std::as_const(content->collectors))
        collectors.append(toJson(collector));
    QJsonArray declined;
    for (const Fingerprint &id : std::as_const(content->declined))
        declined.append(id.toString());
    const QJsonObject json{
        {"version"_L1, kVersion}, {"collectors"_L1, collectors}, {"declined"_L1, declined}};
    return writePrivate(m_path, QJsonDocument(json).toJson(), error);
}

QString machineName(const AppPaths &paths)
{
    // Only looked at: a wrong file is for Reporter to complain about.
    QFile file(paths.configFile(App::Reporter));
    if (file.open(QIODevice::ReadOnly)) {
        const QString name =
            toShownName(QJsonDocument::fromJson(file.readAll())["machine"_L1].toString());
        if (!name.isEmpty())
            return name;
    }
    const QString name = toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
    return name.isEmpty() ? u"unknown"_s : name;
}

} // namespace highraven
