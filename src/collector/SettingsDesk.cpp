#include "collector/SettingsDesk.h"

#include "collector/Board.h"
#include "collector/Ntfy.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QLoggingCategory>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// What config.json holds of the shared settings. The tokens for GitHub and GitLab are shared too,
// though no answer gives them.
constexpr QLatin1StringView kSharedKeys[] = {"rules"_L1, "notify"_L1, "ntfy"_L1, "forges"_L1};

[[noreturn]] void refuse(const QString &message)
{
    throw RequestError(RequestError::Kind::Invalid, message);
}

QJsonObject objectIn(const QJsonObject &body, QLatin1StringView key)
{
    const QJsonValue value = body.value(key);
    if (!value.isObject())
        refuse(u"\"%1\" is not an object"_s.arg(key));
    return value.toObject();
}

// `changes` over `whole`.
QJsonObject over(QJsonObject whole, const QJsonObject &changes)
{
    for (auto it = changes.begin(); it != changes.end(); ++it)
        whole.insert(it.key(), it.value());
    return whole;
}

bool isSharedSame(const CollectorConfig &a, const CollectorConfig &b)
{
    return a.rules == b.rules && a.notices == b.notices && a.ntfy == b.ntfy;
}

QString nameOf(CollectorConfig::Role role)
{
    switch (role) {
    case CollectorConfig::Role::Primary:
        break;
    case CollectorConfig::Role::Secondary:
        return u"secondary"_s;
    case CollectorConfig::Role::Off:
        return u"off"_s;
    }
    return u"primary"_s;
}

// Where a token for ntfy goes.
bool isSameServer(const NtfyAddress &a, const NtfyAddress &b)
{
    return a.server.scheme() == b.server.scheme() && a.server.host() == b.server.host() &&
           a.server.port() == b.server.port();
}

} // namespace

SettingsDesk::SettingsDesk(const AppPaths &paths, Board &board, Store &store,
                           const CollectorConfig &running, Hooks hooks, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_board(board),
      m_store(store),
      m_running(running),
      m_hooks(std::move(hooks)),
      m_revision(store.settingsRevision())
{
    // Changed by hand since the last start, or the first start.
    if (const auto digest = fileDigest();
        m_revision.number == 0 || (digest && *digest != m_revision.configDigest)) {
        Store::SettingsRevision next{m_revision.number + 1, digest.value_or(QString())};
        m_store.setSettingsRevision(next);
        m_revision = next;
    }
    connect(&board, &Board::categoriesChanged, this, &SettingsDesk::noteChange);
    connect(&board, &Board::accountNamesChanged, this, &SettingsDesk::noteChange);
    connect(&board, &Board::looksChanged, this, &SettingsDesk::noteChange);
}

SharedSettings SettingsDesk::shared() const
{
    SharedSettings settings;
    settings.revision = m_revision.number;
    // One started by hand while the app has it Off works as a primary.
    if (m_running.isSecondary()) {
        settings.role = nameOf(m_running.role);
        settings.primary = SharedSettings::Primary{m_running.primary->name,
                                                   m_running.primary->fingerprint.toString()};
        settings.copiedAt = m_running.primary->copiedAt;
        settings.copy = m_copy;
    }
    settings.categories = m_board.categories();
    const QHash<QString, QString> &names = m_board.accountNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it)
        settings.accountNames.insert(it.key(), it.value());
    settings.looks = m_board.looks();
    settings.rules = m_running.rules;
    settings.notices = m_running.notices;
    settings.ntfy = m_running.ntfy;
    settings.ntfy.token.clear();
    settings.hasNtfyToken = !m_running.ntfy.token.isEmpty();
    return settings;
}

SharedSettings SettingsDesk::changeShared(const QJsonObject &body)
{
    for (const QString &key : body.keys()) {
        if (key != "rules"_L1 && key != "notify"_L1 && key != "ntfy"_L1)
            refuse(u"\"%1\" is not changed here: only \"rules\", \"notify\" and \"ntfy\" are"_s.arg(
                key));
    }
    const CollectorConfig before = file();
    CollectorConfig after = before;
    QString error;
    if (body.contains("rules"_L1)) {
        const auto rules =
            Rules::fromJson(over(before.rules.toJson(), objectIn(body, "rules"_L1)), error);
        if (!rules)
            refuse(error);
        after.rules = *rules;
    }
    if (body.contains("notify"_L1)) {
        const auto notices = NoticeRules::fromJson(
            over(before.notices.toJson(), objectIn(body, "notify"_L1)), error);
        if (!notices)
            refuse(error);
        after.notices = *notices;
    }
    if (body.contains("ntfy"_L1)) {
        const QJsonObject ntfy = objectIn(body, "ntfy"_L1);
        const bool keepsToken = !ntfy.contains("token"_L1);
        if (!keepsToken &&
            (!ntfy["token"_L1].isString() || !Ntfy::isToken(ntfy["token"_L1].toString().trimmed())))
            refuse(u"the \"token\" of \"ntfy\" has a space or an odd character in it"_s);
        const auto address = NtfyAddress::fromJson(
            over({{"address"_L1, before.ntfy.address()}, {"token"_L1, before.ntfy.token}}, ntfy),
            error);
        if (!address)
            refuse(error);
        // Whoever does not know the token must not have it sent somewhere else.
        if (keepsToken && !before.ntfy.token.isEmpty() && address->isSet() &&
            !isSameServer(*address, before.ntfy))
            refuse(u"another server of ntfy needs the \"token\" again, or \"\" for none"_s);
        after.ntfy = *address;
    }
    write(before, after);
    const CollectorConfig now = file();
    if (!isSharedSame(now, m_running)) {
        m_hooks.apply(now);
        m_running.rules = now.rules;
        m_running.notices = now.notices;
        m_running.ntfy = now.ntfy;
        noteChange();
    }
    return shared();
}

OwnSettings SettingsDesk::own() const
{
    const CollectorConfig now = file();
    OwnSettings own;
    own.name = now.name;
    own.listen = now.listen;
    own.port = now.port.value_or(m_paths.ports().collector);
    own.role = nameOf(now.role);
    own.otherComputers = now.isSecondary() && now.otherComputers;
    own.restart = now.name != m_running.name || now.listen != m_running.listen ||
                  now.port != m_running.port || now.isSecondary() != m_running.isSecondary() ||
                  now.takesOthers() != m_running.takesOthers();
    return own;
}

OwnSettings SettingsDesk::changeOwn(const QJsonObject &body)
{
    for (const QString &key : body.keys()) {
        if (key != "name"_L1 && key != "listen"_L1 && key != "port"_L1 && key != "role"_L1 &&
            key != "other_computers"_L1)
            refuse(u"\"%1\" is not a setting of this collector's own"_s.arg(key));
    }
    const CollectorConfig before = file();
    // A collector becomes a secondary with its primary's yes, and a secondary the primary with
    // Make This the Primary (docs/one-app.md, "Becoming a secondary"): neither through this.
    // It changes nothing: the app writes the role itself, as it has to know it while no collector
    // runs.
    if (const QJsonValue role = body.value("role"_L1);
        !role.isUndefined() && role != QJsonValue(nameOf(before.role)) &&
        (role != QJsonValue("primary"_L1) || before.isSecondary())) {
        refuse(before.isSecondary() ? u"this secondary stays one: it is not made the primary here"_s
                                    : u"this collector can only be a primary"_s);
    }
    CollectorConfig after = before;
    QString error;
    if (!CollectorConfig::readOwn(body, after, error))
        refuse(error);
    // A secondary's switch (docs/one-app.md, "A secondary for other computers"). A primary takes
    // other computers wherever it listens, and one that becomes a secondary starts with it off.
    if (const QJsonValue others = body.value("other_computers"_L1); !others.isUndefined()) {
        if (!others.isBool())
            refuse(u"\"other_computers\" is not true or false"_s);
        if (!before.isSecondary() && others.toBool()) {
            throw RequestError(RequestError::Kind::Conflict,
                               u"only a secondary has this switch: a primary takes other "
                               "computers wherever it listens"_s);
        }
        after.otherComputers = before.isSecondary() && others.toBool();
    }
    // The port that it is to listen on already, though the file does not say it.
    if (after.port && after.port == before.port.value_or(m_paths.ports().collector))
        after.port = before.port;
    if (const QString why = m_hooks.whyNotAt(after); !why.isEmpty())
        throw RequestError(RequestError::Kind::Conflict, why);
    write(before, after);
    return own();
}

void SettingsDesk::noteChange()
{
    try {
        const Store::SettingsRevision next{m_revision.number + 1,
                                           fileDigest().value_or(m_revision.configDigest)};
        m_store.setSettingsRevision(next);
        m_revision = next;
    } catch (const StoreError &error) {
        qWarning("cannot count a change of the settings: %s", qPrintable(error.message()));
    }
    emit changed();
}

void SettingsDesk::takeCopy(const CollectorConfig &copied)
{
    if (copied.rules != m_running.rules || copied.notices != m_running.notices) {
        CollectorConfig next = m_running;
        next.rules = copied.rules;
        next.notices = copied.notices;
        m_hooks.apply(next);
    }
    m_running.rules = copied.rules;
    m_running.notices = copied.notices;
    m_running.forges = copied.forges;
    m_running.primary = copied.primary;
    noteChange();
}

bool SettingsDesk::followPrimary(const Fingerprint &id, const QString &name, QString &error)
{
    if (!m_running.isSecondary() || !m_running.primary)
        return true;
    m_running.primary->fingerprint = id;
    m_running.primary->name = name;
    const auto file = CollectorConfig::read(m_paths, error);
    bool isWritten = false;
    if (file) {
        QJsonObject next = *file;
        QJsonObject primary = next.value("primary"_L1).toObject();
        primary.insert("name"_L1, name);
        primary.insert("fingerprint"_L1, id.toString());
        next.insert("primary"_L1, primary);
        isWritten = CollectorConfig::fromJson(m_paths, next, error) &&
                    ensurePrivateFolder(m_paths.dataFolder(App::Collector), &error) &&
                    writePrivateFile(m_paths.configFile(App::Collector),
                                     QJsonDocument(next).toJson(), &error);
    }
    noteChange();
    return isWritten;
}

void SettingsDesk::setCopy(const SharedSettings::Copy &copy)
{
    if (copy == m_copy)
        return;
    m_copy = copy;
    noteChange();
}

CollectorConfig SettingsDesk::file() const
{
    QString error;
    const auto config = CollectorConfig::load(m_paths, error);
    if (!config) {
        // The message can hold paths of this machine.
        qWarning("cannot change the settings: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Conflict,
                           u"the collector's config.json has a mistake in it, which has to be put "
                           "right there first: the collector's log names it"_s);
    }
    return *config;
}

std::optional<QString> SettingsDesk::fileDigest() const
{
    QString error;
    const auto json = CollectorConfig::read(m_paths, error);
    if (!json)
        return std::nullopt;
    QJsonObject shared;
    for (const QLatin1StringView key : kSharedKeys) {
        if (json->contains(key))
            shared.insert(key, json->value(key));
    }
    return QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(shared).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256)
            .toHex());
}

void SettingsDesk::write(const CollectorConfig &before, const CollectorConfig &after) const
{
    QString error;
    if (!CollectorConfig::change(m_paths, before, after, error)) {
        qWarning("cannot change the settings: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Failed,
                           u"the collector cannot write its config.json"_s);
    }
}

} // namespace highraven
