#include "collector/SettingsCopy.h"

#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/SettingsDesk.h"
#include "forge/ForgeConfig.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "protocol/NoticeRules.h"
#include "protocol/Rules.h"
#include "protocol/Text.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSet>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// As the board keeps them.
constexpr qsizetype kMaxName = 64;

bool isCleanName(const QString &name)
{
    return !name.isEmpty() && name.size() <= kMaxName &&
           cleanName(name.simplified(), kMaxName) == name;
}

bool isColour(const QString &colour)
{
    static const QRegularExpression pattern(u"^#[0-9a-f]{6}\\z"_s);
    return pattern.match(colour).hasMatch();
}

std::optional<Categories> categoriesOf(const QJsonValue &value, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
    if (!value.isObject() || !value["categories"_L1].isArray() || !value["projects"_L1].isObject())
        return fail(u"\"categories\" is not an object with \"categories\" and \"projects\""_s);
    Categories all;
    QSet<qint64> ids;
    QSet<QString> names;
    const QJsonArray categories = value["categories"_L1].toArray();
    for (const QJsonValue &one : categories) {
        const qint64 id = one["id"_L1].toInteger(-1);
        const Category category{id, one["name"_L1].toString(), one["colour"_L1].toString()};
        if (!one.isObject() || id <= 0 || ids.contains(id))
            return fail(u"a category has no ID of its own"_s);
        if (!isCleanName(category.name) || names.contains(category.name.toCaseFolded()))
            return fail(u"the category %1 has no name of its own"_s.arg(id));
        if (!isColour(category.colour))
            return fail(u"the colour of the category %1 is not #rrggbb"_s.arg(id));
        ids.insert(id);
        names.insert(category.name.toCaseFolded());
        all.categories.append(category);
    }
    const QJsonObject projects = value["projects"_L1].toObject();
    for (auto it = projects.begin(); it != projects.end(); ++it) {
        const qint64 id = it.value().toInteger(-1);
        if (it.key().trimmed().isEmpty() || !ids.contains(id))
            return fail(u"the default of a project is no category"_s);
        all.projects.insert(it.key(), id);
    }
    return all;
}

std::optional<QHash<QString, QString>> accountNamesOf(const QJsonValue &value, QString &error)
{
    if (!value.isArray()) {
        error = u"\"accounts\" is not a list"_s;
        return std::nullopt;
    }
    QHash<QString, QString> names;
    const QJsonArray accounts = value.toArray();
    for (const QJsonValue &account : accounts) {
        const QString id = account["id"_L1].toString();
        const QString name = account["name"_L1].toString();
        if (id.isEmpty() || names.contains(id) || !isCleanName(name)) {
            error = u"an account has no ID or no name of its own"_s;
            return std::nullopt;
        }
        names.insert(id, name);
    }
    return names;
}

} // namespace

std::optional<CopiedSettings> CopiedSettings::fromJson(const QJsonObject &json, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
    CopiedSettings copy;
    const auto categories = categoriesOf(json.value("categories"_L1), error);
    if (!categories)
        return std::nullopt;
    copy.categories = *categories;
    const auto names = accountNamesOf(json.value("accounts"_L1), error);
    if (!names)
        return std::nullopt;
    copy.accountNames = *names;
    const QJsonValue looks = json.value("looks"_L1);
    if (!looks.isUndefined() && !looks.isArray())
        return fail(u"\"looks\" is not a list"_s);
    copy.looks = PillLooks::fromJson(looks.toArray());

    const QJsonValue rules = json.value("rules"_L1);
    if (!rules.isObject())
        return fail(u"\"rules\" is not an object"_s);
    if (!Rules::fromJson(rules.toObject(), error, Rules::Unknown::Skip))
        return std::nullopt;
    copy.rules = rules.toObject();
    const QJsonValue notify = json.value("notify"_L1);
    if (!notify.isObject())
        return fail(u"\"notify\" is not an object"_s);
    if (!NoticeRules::fromJson(notify, error, Rules::Unknown::Skip))
        return std::nullopt;
    copy.notify = notify.toObject();
    // Only the answer to a secondary's token has them, even when there are none.
    const QJsonValue forges = json.value("forges"_L1);
    if (!forges.isArray())
        return fail(u"\"forges\" is not a list: the answer is not one for a secondary"_s);
    const auto config = ForgeConfig::fromJson(forges, error);
    if (!config)
        return std::nullopt;
    copy.forges = forges.toArray();
    // A primary that is older says nothing of it.
    const QJsonArray places = json.value("forges_of_others"_L1).toArray();
    for (const QJsonValue &place : places) {
        const qint64 index = place.toInteger(-1);
        if (index < 0 || index >= config->entries().size())
            return fail(u"\"forges_of_others\" names an entry that is not there"_s);
        copy.forgesOfOthers.insert(config->entries().at(index).digest());
    }
    return copy;
}

SettingsCopy::SettingsCopy(const AppPaths &paths, const Fingerprint &primary, Board &board,
                           SettingsDesk &settings, ForgePoller &forges)
    : m_paths(paths), m_primary(primary), m_board(board), m_settings(settings), m_forges(forges)
{
}

bool SettingsCopy::take(const QJsonObject &json, Time now, QString &error)
{
    const auto copy = CopiedSettings::fromJson(json, error);
    if (!copy)
        return false;

    // What config.json says now counts: its own settings may have changed since the start.
    const QString path = m_paths.configFile(App::Collector);
    const auto file = CollectorConfig::read(m_paths, error);
    const auto before =
        file ? CollectorConfig::fromJson(m_paths, *file, error) : std::optional<CollectorConfig>();
    if (!before) {
        // The message can hold paths of this machine.
        qWarning("cannot copy the settings: %s", qPrintable(error));
        error = u"the collector's config.json has a mistake in it, which has to be put right "
                "there first: the collector's log names it"_s;
        return false;
    }
    QJsonObject next = *file;
    next.insert("rules"_L1, copy->rules);
    next.insert("notify"_L1, copy->notify);
    if (copy->forges.isEmpty())
        next.remove("forges"_L1);
    else
        next.insert("forges"_L1, copy->forges);
    QJsonObject primary = next.value("primary"_L1).toObject();
    primary.insert("copied_at"_L1, timeToText(now));
    next.insert("primary"_L1, primary);
    const auto after = CollectorConfig::fromJson(m_paths, next, error);
    if (!after)
        return false;

    const QByteArray oldContent = QJsonDocument(*file).toJson();
    const QSet<QString> oldOfOthers = m_forges.byOthers();
    bool isWritten = false;
    try {
        // Before the file has them. Those of before stay until it is written.
        m_forges.setByOthers(oldOfOthers | copy->forgesOfOthers);
        m_board.takeCopy(copy->categories, copy->accountNames, copy->looks, m_primary.toString(),
                         [&] {
                             QString why;
                             if (!ensurePrivateFolder(m_paths.dataFolder(App::Collector), &why) ||
                                 !writePrivateFile(path, QJsonDocument(next).toJson(), &why))
                                 throw StoreError(why);
                             isWritten = true;
                         });
    } catch (const StoreError &problem) {
        // The database's end of the transaction failed after the file was written: the file goes
        // back to what it was, so that neither has the copy.
        if (isWritten)
            writePrivateFile(path, oldContent);
        qWarning("cannot store the copied settings: %s", qPrintable(problem.message()));
        error = u"they cannot be stored: the collector's log says why"_s;
        return false;
    }

    try {
        m_settings.takeCopy(*after);
    } catch (const StoreError &problem) {
        qWarning("the copied rules count after a restart: %s", qPrintable(problem.message()));
    }
    try {
        m_forges.setByOthers(copy->forgesOfOthers);
    } catch (const StoreError &problem) {
        qWarning("cannot store who added the copied tokens: %s", qPrintable(problem.message()));
    }
    if (after->forges.entries() != before->forges.entries() || oldOfOthers != m_forges.byOthers())
        m_forges.setConfig(after->forges);
    return true;
}

bool SettingsCopy::dropForges(QString &error)
{
    const auto file = CollectorConfig::read(m_paths, error);
    if (!file)
        return false;
    if (!file->contains("forges"_L1))
        return true;
    QJsonObject next = *file;
    next.remove("forges"_L1);
    const auto after = CollectorConfig::fromJson(m_paths, next, error);
    if (!after ||
        !writePrivateFile(m_paths.configFile(App::Collector), QJsonDocument(next).toJson(), &error))
        return false;
    m_forges.setConfig(after->forges);
    m_settings.noteChange();
    return true;
}

} // namespace highraven
