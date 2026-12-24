#include "notices/NoticeState.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Waits of weeks. Two collectors tell of the same one within a minute or after a trip at most.
constexpr qsizetype kMaxShown = 1000;
// What only tells of something that happened stays among them until its session is archived.
constexpr qsizetype kMaxShowing = 200;

// Empty without it, or for a damaged one: then it starts afresh, and at worst a notice shows again.
QJsonObject read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

// Up to 0.3 Watcher showed the notifications. What was set and shown there goes on here.
QJsonObject readOfWatcher(const AppPaths &paths)
{
    QJsonObject json = read(paths.dataFolder(App::Watcher) + u"/notices.json"_s);
    const QJsonObject config = read(paths.configFile(App::Watcher));
    json.insert("machines"_L1, config["notifications"_L1]["machines"_L1]);
    return json;
}

QStringList toTexts(const QJsonValue &list)
{
    QStringList texts;
    const QJsonArray array = list.toArray();
    for (const QJsonValue &text : array)
        texts.append(text.toString());
    return texts;
}

} // namespace

NoticeState::NoticeState(const AppPaths &paths)
    : m_file(paths.dataFolder(App::Ui) + u"/notices.json"_s)
{
    const QJsonObject json = QFile::exists(m_file) ? read(m_file) : readOfWatcher(paths);
    m_off = json.value("off"_L1).toBool();
    m_always = json.value("always"_L1).toBool();
    m_machines = toTexts(json.value("machines"_L1));
    m_shown = toTexts(json.value("shown"_L1));
    const QJsonArray showing = json.value("showing"_L1).toArray();
    for (const QJsonValue &one : showing)
        m_showing.append(ShownNotice::fromJson(one.toObject()));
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

void NoticeState::setShowing(const QList<ShownNotice> &showing)
{
    m_showing = showing;
    if (m_showing.size() > kMaxShowing)
        m_showing.remove(0, m_showing.size() - kMaxShowing);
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
    QJsonArray showing;
    for (const ShownNotice &one : std::as_const(m_showing))
        showing.append(one.toJson());
    const QJsonObject json{{"off"_L1, m_off},
                           {"always"_L1, m_always},
                           {"machines"_L1, QJsonArray::fromStringList(m_machines)},
                           {"shown"_L1, QJsonArray::fromStringList(m_shown)},
                           {"showing"_L1, showing},
                           {"last"_L1, last}};
    return ensurePrivateFolder(QFileInfo(m_file).path(), error) &&
           writePrivateFile(m_file, QJsonDocument(json).toJson(QJsonDocument::Compact), error);
}

} // namespace highraven
