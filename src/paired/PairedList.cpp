#include "paired/PairedList.h"

#include "platform/core/PrivateFiles.h"
#include "secure/PrivateStore.h"
#include "secure/ShownName.h"

#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSysInfo>
#include <QThread>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kVersion = 1;
// For a change of another program, which takes some milliseconds.
constexpr int kLockWait = 5000;
constexpr int kLookEvery = 20;
constexpr int kMostRefusals = 50; // one after another

// QLockFile's own wait is not enough. It gives up at once when the system refuses the file, which
// Windows also does for a moment while another program lets go of it. And its pauses grow to
// seconds, in which others can take the lock again and again.
bool takeLock(QLockFile &lock)
{
    const QDeadlineTimer deadline(kLockWait);
    int refusals = 0;
    while (!lock.tryLock(0)) {
        refusals = lock.error() == QLockFile::LockFailedError ? 0 : refusals + 1;
        if (deadline.hasExpired() || refusals > kMostRefusals)
            return false;
        QThread::msleep(kLookEvery);
    }
    return true;
}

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
    if (!collector.collectorToken.isEmpty())
        json.insert("collector_token"_L1, QString::fromLatin1(collector.collectorToken));
    if (collector.last)
        json.insert("address"_L1, collector.last->toString());
    if (!collector.byHand.isEmpty()) {
        QJsonArray places;
        for (const HostPort &place : collector.byHand)
            places.append(place.toString());
        json.insert("addresses_by_hand"_L1, places);
    }
    if (collector.successors.revision > 0)
        json.insert("successors"_L1, collector.successors.toJson());
    return json;
}

std::optional<KnownCollector> collectorFrom(const QJsonObject &json)
{
    KnownCollector collector;
    const auto id = Fingerprint::fromString(json.value("fingerprint"_L1).toString());
    collector.reporterToken = json.value("reporter_token"_L1).toString().toLatin1();
    collector.uiToken = json.value("ui_token"_L1).toString().toLatin1();
    collector.collectorToken = json.value("collector_token"_L1).toString().toLatin1();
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
    // One that is damaged is asked for again.
    collector.successors =
        Successors::fromJson(json.value("successors"_L1).toObject()).value_or(Successors());
    return collector;
}

// One that is off the list, or that stands in for a collector that is not the main one any more.
void dropOldStandIn(PairedList::Content &content)
{
    if (content.standIn &&
        (content.collectors.isEmpty() ||
         content.collectors.first().id != content.standIn->insteadOf ||
         content.standIn->id == content.standIn->insteadOf || !content.find(content.standIn->id)))
        content.standIn.reset();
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

bool PairedList::Content::makeMain(const Fingerprint &id)
{
    const auto it = std::ranges::find(collectors, id, &KnownCollector::id);
    if (it == collectors.end())
        return false;
    std::rotate(collectors.begin(), it, it + 1);
    return true;
}

bool PairedList::Content::useInstead(const Fingerprint &id)
{
    if (!find(id) || collectors.first().id == id)
        return false;
    standIn = StandIn{id, collectors.first().id};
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
    const QJsonValue standIn = document["stand_in"_L1];
    const auto id = Fingerprint::fromString(standIn["collector"_L1].toString());
    const auto insteadOf = Fingerprint::fromString(standIn["instead_of"_L1].toString());
    if (id && insteadOf)
        content.standIn = StandIn{*id, *insteadOf};
    dropOldStandIn(content);
    return content;
}

bool PairedList::change(const std::function<void(Content &)> &change, QString *error) const
{
    if (!ensurePrivateFolder(QFileInfo(m_path).absolutePath(), error))
        return false;
    QLockFile lock(m_path + u".lock"_s);
    if (!takeLock(lock)) {
        *error = u"%1 is in use by another program"_s.arg(m_path);
        return false;
    }
    auto content = load(error);
    if (!content)
        return false;
    const Content before = *content;
    change(*content);
    dropOldStandIn(*content);
    if (*content == before)
        return true;
    QJsonArray collectors;
    for (const KnownCollector &collector : std::as_const(content->collectors))
        collectors.append(toJson(collector));
    QJsonArray declined;
    for (const Fingerprint &id : std::as_const(content->declined))
        declined.append(id.toString());
    QJsonObject json{
        {"version"_L1, kVersion}, {"collectors"_L1, collectors}, {"declined"_L1, declined}};
    if (content->standIn) {
        json.insert("stand_in"_L1,
                    QJsonObject{{"collector"_L1, content->standIn->id.toString()},
                                {"instead_of"_L1, content->standIn->insteadOf.toString()}});
    }
    return writePrivate(m_path, QJsonDocument(json).toJson(), error);
}

QString machineName(const AppPaths &paths)
{
    // Only looked at: a wrong file is for Reporter to complain about.
    QFile file(paths.configFile(App::Reporter));
    if (file.open(QIODevice::ReadOnly)) {
        const QString name =
            QJsonDocument::fromJson(file.readAll())["machine"_L1].toString().trimmed();
        if (!name.isEmpty())
            return toShownName(name);
    }
    return toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
}

} // namespace highraven
