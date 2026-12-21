#include "collector/MoveDesk.h"

#include "collector/Machines.h"
#include "secure/ShownName.h"
#include "secure/Tokens.h"

#include <QJsonArray>
#include <QLoggingCategory>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A token is 47 characters; anything far longer is no token.
constexpr qsizetype kLongestToken = 200;

MoveDesk::Answer failure(int status, QLatin1StringView code, const QString &message)
{
    return {status, {{"error"_L1, code}, {"message"_L1, message}}};
}

MoveDesk::Answer malformed(const QString &message)
{
    return failure(400, "bad_request"_L1, message);
}

std::optional<QByteArray> tokenIn(const QJsonObject &message, QLatin1StringView key)
{
    const QJsonValue value = message.value(key);
    if (!value.isString())
        return std::nullopt;
    const QByteArray token = value.toString().toLatin1();
    if (token.isEmpty() || token.size() > kLongestToken)
        return std::nullopt;
    return token;
}

// 32 random bytes as lower-case hexadecimal.
bool isKey(const QString &key)
{
    return key.size() == 64 && std::ranges::all_of(key, [](QChar c) {
               return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
           });
}

// The names of the other collectors that said they took the old one's place too, for the log: the
// owner of this one sees that there are two roots (docs/protocol.md, "Two secondaries that both
// became the primary").
std::optional<QStringList> othersIn(const QJsonValue &value)
{
    if (value.isUndefined())
        return QStringList();
    if (!value.isArray())
        return std::nullopt;
    QStringList names;
    for (const auto &entry : value.toArray()) {
        const QString name = entry["name"_L1].toString();
        if (!entry.isObject() || !isShownName(name) ||
            !Fingerprint::fromString(entry["fingerprint"_L1].toString()))
            return std::nullopt;
        names.append(name);
    }
    return names;
}

} // namespace

MoveDesk::MoveDesk(Machines &machines, Clock clock)
    : m_machines(machines), m_clock(std::move(clock))
{
}

MoveDesk::Answer MoveDesk::answer(const QJsonObject &message,
                                  const std::optional<CollectorConfig::Replaces> &replaces)
{
    const auto now = m_clock();
    m_given.removeIf([now](const auto &given) { return now - given.value().at > kSameAnswer; });

    const QJsonValue version = message.value("version"_L1);
    if (!version.isDouble() || version.toInt() < 1)
        return malformed(u"\"version\" is missing"_s);
    if (version.toInt() != kVersion) {
        Answer answer = failure(426, "protocol_version"_L1, u"another version of moving"_s);
        answer.body.insert("version"_L1, kVersion);
        return answer;
    }
    const auto from = Fingerprint::fromString(message.value("replaces"_L1).toString());
    const QString name = message.value("name"_L1).toString();
    const auto reporterToken = tokenIn(message, "reporter_token"_L1);
    const auto uiToken = tokenIn(message, "ui_token"_L1);
    const QString key = message.value("key"_L1).toString();
    const QJsonValue secondary = message.value("secondary"_L1);
    const QJsonValue pairedValue = message.value("paired_ui_token"_L1);
    const auto paired = tokenIn(message, "paired_ui_token"_L1);
    const auto others = othersIn(message.value("others"_L1));
    if (!from || !isShownName(name) || name.isEmpty() || !reporterToken || !uiToken ||
        !isKey(key) || (!secondary.isUndefined() && !secondary.isBool()) ||
        (!pairedValue.isUndefined() && !paired) || !others)
        return malformed(u"a move has \"version\", \"replaces\", \"name\", \"reporter_token\", "
                         "\"ui_token\" and \"key\", and maybe \"secondary\", \"paired_ui_token\" "
                         "and \"others\""_s);

    // 1. It took that one's place.
    if (!replaces || replaces->fingerprint != *from)
        return failure(404, "not_replacing"_L1, u"this collector did not take that one's place"_s);

    // 2. Both tokens are of one machine in the list that the old primary gave it.
    const auto list = m_machines.primaryMachines();
    const QList<Machines::OldMachine> old = list && list->primary.id == *from
                                                ? m_machines.oldMachines()
                                                : QList<Machines::OldMachine>();
    const auto known = std::ranges::find_if(old, [&](const Machines::OldMachine &one) {
        // Both, whatever the first says, so that it takes as long.
        const bool isReporter = one.machine.reporterToken.matches(*reporterToken);
        const bool isUi = one.machine.uiToken.matches(*uiToken);
        return isReporter && isUi;
    });
    if (known == old.end())
        return failure(403, "not_known"_L1,
                       u"the tokens are not both of one machine of that collector"_s);

    // 3. Once. The same key a little later gets the same answer, as that one may have been lost.
    const QByteArray keyBytes = key.toLatin1();
    if (isSet(known->movedAt)) {
        const auto given = m_given.constFind(keyBytes);
        if (given != m_given.cend() && given->position == known->position)
            return {200, given->body};
        return failure(409, "moved_already"_L1,
                       u"this computer has moved already: pair it again"_s);
    }

    // Home's own computer held every setting already, and becomes a secondary when Home steps down.
    const bool maySecondary = known->machine.mayBeSecondary || known->machine.isLocal;
    const bool wantsSecondary = secondary.toBool() && maySecondary;
    QJsonObject body;
    if (paired) {
        // Paired here already, as this collector's own computer, or one that reports to it.
        const Access access = m_machines.accessOf("Bearer " + *paired, false);
        if (!access.everything || access.machine == 0)
            return failure(403, "not_known"_L1,
                           u"the token for this collector is not of a machine that is paired "
                           "with it"_s);
        body.insert("paired_already"_L1, true);
        if (wantsSecondary) {
            m_machines.allowSecondary(access.machine, true);
            const auto token = m_machines.askSecondary(access.machine);
            if (token && token->isAllowed)
                body.insert("collector_token"_L1, QString::fromLatin1(token->token));
        }
        m_machines.noteMoved(known->position);
    } else {
        const QByteArray reporter = newToken(TokenKind::Reporter);
        const QByteArray ui = newToken(TokenKind::Ui);
        const QByteArray collector = wantsSecondary ? newToken(TokenKind::Collector) : QByteArray();
        m_machines.addMoved({known->machine.name, TokenHash::of(reporter), TokenHash::of(ui), false,
                             collector.isEmpty() ? TokenHash() : TokenHash::of(collector)},
                            known->position);
        body = {{"reporter_token"_L1, QString::fromLatin1(reporter)},
                {"ui_token"_L1, QString::fromLatin1(ui)}};
        if (!collector.isEmpty())
            body.insert("collector_token"_L1, QString::fromLatin1(collector));
    }
    m_given.insert(keyBytes, {known->position, body, now});
    if (!others->isEmpty()) {
        qWarning("\"%s\" moved here, and says that %s took the place of \"%s\" too",
                 qPrintable(known->machine.name), qPrintable(others->join(u", "_s)),
                 qPrintable(replaces->name));
    }
    return {200, body};
}

} // namespace highraven
