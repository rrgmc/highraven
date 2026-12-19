#include "reporter/NoticeState.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Waits of weeks. Two collectors tell of the same one within a minute or after a trip at most.
constexpr qsizetype kMaxShown = 1000;

} // namespace

NoticeState::NoticeState(const AppPaths &paths)
    : m_file(paths.dataFolder(App::Reporter) + u"/notices.json"_s)
{
    // Without it, or with a damaged one, it starts afresh: at worst a notice shows again.
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    m_off = json.value("off"_L1).toBool();
    m_always = json.value("always"_L1).toBool();
    const QJsonArray shown = json.value("shown"_L1).toArray();
    for (const QJsonValue &wait : shown)
        m_shown.append(wait.toString());
    const QJsonObject last = json.value("last"_L1).toObject();
    for (auto it = last.begin(); it != last.end(); ++it)
        m_lastIds.insert(it.key(), it.value().toInteger());
}

void NoticeState::setOff(bool off)
{
    m_off = off;
    // Turned on again it starts from then on, not with what came meanwhile.
    m_lastIds.clear();
}

void NoticeState::setShown(const QString &wait)
{
    m_shown.append(wait);
    if (m_shown.size() > kMaxShown)
        m_shown.remove(0, m_shown.size() - kMaxShown);
}

std::optional<qint64> NoticeState::lastId(const QString &collector) const
{
    const auto id = m_lastIds.constFind(collector);
    return id == m_lastIds.constEnd() ? std::nullopt : std::optional(*id);
}

void NoticeState::setLastId(const QString &collector, qint64 id)
{
    m_lastIds.insert(collector, id);
}

void NoticeState::keepOnly(const QStringList &collectors)
{
    m_lastIds.removeIf(
        [&collectors](const auto &last) { return !collectors.contains(last.key()); });
}

bool NoticeState::save(QString *error)
{
    QJsonObject last;
    for (auto it = m_lastIds.cbegin(); it != m_lastIds.cend(); ++it)
        last.insert(it.key(), it.value());
    const QJsonObject json{{"off"_L1, m_off},
                           {"always"_L1, m_always},
                           {"shown"_L1, QJsonArray::fromStringList(m_shown)},
                           {"last"_L1, last}};
    return writePrivateFile(m_file, QJsonDocument(json).toJson(QJsonDocument::Compact), error);
}

} // namespace highraven
