#include "collector/Api.h"

#include "collector/ApiRoutes.h"
#include "collector/Board.h"
#include "collector/ClaimDesk.h"
#include "collector/ForgeSettings.h"
#include "collector/LiveStream.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "collector/PhoneDesk.h"
#include "collector/SettingsDesk.h"
#include "collector/StepDown.h"
#include "collector/StoreError.h"
#include "protocol/Json.h"
#include "protocol/Machine.h"
#include "protocol/ProtocolVersion.h"
#include "protocol/SessionMark.h"

#include <highraven/Version.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <chrono>
#include <functional>
#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPageSize = 100;
constexpr int kMaxPageSize = 1000;
// Of the notices that one request says were handled.
constexpr int kMaxHandled = 200;
// Longer than that nobody has used a machine anyway, and it is far from what a clock can count.
constexpr std::chrono::milliseconds kLongestIdle = std::chrono::hours(10 * 365 * 24);
// Far more than a machine's queue sends at once.
constexpr qsizetype kMaxBody = 16 * 1024 * 1024;
// From anyone, who has not shown a token. The largest message of pairing has 400 bytes.
constexpr qsizetype kMaxStrangersBody = 4 * 1024;

HttpResponse json(const QJsonObject &object, int status = 200)
{
    HttpResponse response;
    response.status = status;
    response.type = "application/json";
    response.body = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return response;
}

HttpResponse nothing()
{
    HttpResponse response;
    response.status = 204;
    return response;
}

HttpResponse failure(int status, QLatin1StringView code, const QString &message)
{
    return json({{"error"_L1, code}, {"message"_L1, message}}, status);
}

HttpResponse noSuchPath()
{
    return failure(404, "not_found"_L1, u"there is nothing at this path"_s);
}

// A client that is newer than this collector. Its events are fine: they can be sent again once the
// collector is upgraded, so nothing is refused for good.
HttpResponse tooNew()
{
    return json({{"error"_L1, "protocol_version"_L1},
                 {"message"_L1, u"this collector is older than the client"_s},
                 {"version"_L1, protocolVersion()}},
                426);
}

// Whose sessions are not the caller's: those of every other machine that is paired now, but for one
// of the same name. That is this machine, paired again without having been removed, or another one
// that its owner let in under this name. The collector's own computer has one entry, whatever its
// name.
EventSender senderOf(const Access &access, const QList<Machine> &machines)
{
    EventSender sender{access.machine, {}, access.isOtherComputer, {}};
    if (access.machine == 0)
        return sender;
    const auto own = std::ranges::find(machines, access.machine, &Machine::id);
    if (own != machines.end())
        sender.name = own->name;
    for (const Machine &other : machines) {
        const bool canBeThisOne =
            !other.isLocal && other.name.compare(sender.name, Qt::CaseInsensitive) == 0;
        if (other.id != access.machine && !other.isViewer && !canBeThisOne)
            sender.others.insert(other.id, other.name);
    }
    return sender;
}

HttpResponse unauthorized(const Access &access)
{
    HttpResponse response =
        access.wasRemoved
            ? failure(401, "removed"_L1, u"this machine was removed from the collector"_s)
        : access.wasRevoked
            ? failure(401, "revoked"_L1,
                      u"the collector's owner took back this secondary's token: delete what was "
                      "copied"_s)
            : failure(401, "unauthorized"_L1, u"the token is missing or wrong"_s);
    response.headers.append(QHttpHeaders::WellKnownHeader::WWWAuthenticate, "Bearer");
    return response;
}

// A token of a machine of a collector that stepped down (docs/protocol.md, "Stepping down"): the
// machine moves to the one in its place after its user's yes, and stays paired here meanwhile.
HttpResponse moved(const QJsonObject &movedTo)
{
    QJsonObject body{{"error"_L1, "moved"_L1},
                     {"message"_L1, u"this collector has stepped down: \"%1\" took its place"_s.arg(
                                        movedTo["primary"_L1]["name"_L1].toString())}};
    for (auto it = movedTo.begin(); it != movedTo.end(); ++it)
        body.insert(it.key(), it.value());
    HttpResponse response = json(body, 401);
    response.headers.append(QHttpHeaders::WellKnownHeader::WWWAuthenticate, "Bearer");
    return response;
}

// Opening pairing at a secondary that takes no other computers.
[[noreturn]] void refusePairingOthers()
{
    throw RequestError(RequestError::Kind::Conflict,
                       QStringLiteral("this secondary takes no other computers: turn on \"Let "
                                      "other computers report to this one\" first"));
}

[[noreturn]] void refuseSecondaryViewer()
{
    throw RequestError(RequestError::Kind::Conflict,
                       QStringLiteral("that is a viewer, a phone or tablet: it has no collector "
                                      "that could be a secondary"));
}

// Another computer's token, at a secondary that takes no other computers now (docs/one-app.md, "A
// secondary for other computers"). Not 401 or 403, which would tell the machine that it was
// removed: its events wait until the switch is on again, as for a collector that is not there.
HttpResponse othersOff()
{
    return failure(503, "others_off"_L1,
                   u"this collector takes no other computers now: their events wait until it "
                   "does again"_s);
}

QByteArray authorizationOf(const QHttpHeaders &headers)
{
    return headers.value(QHttpHeaders::WellKnownHeader::Authorization).toByteArray();
}

HttpResponse wrongMethod(const QByteArrayList &known)
{
    HttpResponse response =
        failure(405, "method_not_allowed"_L1, u"this path does not have that method"_s);
    response.headers.append(QHttpHeaders::WellKnownHeader::Allow, known.join(", "));
    return response;
}

using Methods = std::vector<std::pair<QByteArray, std::function<HttpResponse()>>>;

HttpResponse byMethod(const HttpRequest &request, const Methods &methods)
{
    QByteArrayList known;
    for (const auto &[method, answer] : methods) {
        if (request.method == method)
            return answer();
        known.append(method);
    }
    return wrongMethod(known);
}

[[noreturn]] void refuse(const QString &message)
{
    throw RequestError(RequestError::Kind::Invalid, message);
}

QJsonObject bodyOf(const HttpRequest &request)
{
    const QJsonDocument document = QJsonDocument::fromJson(request.body);
    if (!document.isObject())
        refuse(u"the body is not a JSON object"_s);
    return document.object();
}

QString parameter(const HttpRequest &request, const QString &name)
{
    return request.query.queryItemValue(name, QUrl::FullyDecoded);
}

int pageSize(const HttpRequest &request)
{
    const QString text = parameter(request, u"limit"_s);
    if (text.isEmpty())
        return kPageSize;
    bool isNumber = false;
    const int size = text.toInt(&isNumber);
    if (!isNumber || size < 1 || size > kMaxPageSize)
        refuse(u"\"limit\" is not a number from 1 to %1"_s.arg(kMaxPageSize));
    return size;
}

SessionFilter filterOf(const HttpRequest &request)
{
    const QString text = parameter(request, u"filter"_s);
    if (text.isEmpty())
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8());
    if (!document.isObject())
        refuse(u"\"filter\" is not a JSON object"_s);
    return SessionFilter::fromJson(document.object());
}

// What an Hours panel counts.
HoursCount countOf(const HttpRequest &request)
{
    const QString text = parameter(request, u"count"_s);
    if (text.isEmpty())
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8());
    if (!document.isObject())
        refuse(u"\"count\" is not a JSON object"_s);
    return HoursCount::fromJson(document.object());
}

// Which entries of the feed are asked for; none for all of them.
std::optional<ActivityKind> kindOf(const HttpRequest &request)
{
    const QString text = parameter(request, u"kind"_s);
    if (text.isEmpty())
        return {};
    const auto kind = activityKindFromText(text);
    if (!kind)
        refuse(u"\"kind\" is not a kind of activity"_s);
    return kind;
}

std::optional<QString> textIn(const QJsonObject &object, QLatin1StringView key)
{
    const QJsonValue value = object.value(key);
    if (value.isUndefined())
        return std::nullopt;
    if (!value.isString())
        refuse(u"\"%1\" is not a text"_s.arg(key));
    return value.toString();
}

qint64 idIn(const QJsonValue &value)
{
    const qint64 id = value.toInteger(-1);
    if (id < 0)
        refuse(u"a category is not a number"_s);
    return id;
}

// Whether the request changes what a secondary copies from its primary (docs/one-app.md, "What is
// copied"): the categories with their order and colors, the projects' defaults, the names of the
// accounts, the looks of the pills, the tokens for GitHub and GitLab, `rules` and `notify`. Not
// ntfy, which is no copy, and not the marks of a session, its archive and category. Only reading is
// left of them.
bool changesCopied(const HttpRequest &request)
{
    if (request.method == "GET")
        return false;
    const QString &path = request.path;
    if (path == "/categories"_L1 || path.startsWith("/categories/"_L1) ||
        path.startsWith("/projects/"_L1) || path.startsWith("/accounts/"_L1) ||
        path == "/looks"_L1 || path == "/forges/tokens"_L1 || path.startsWith("/forges/tokens/"_L1))
        return true;
    if (path == "/settings"_L1 && request.method == "PUT") {
        const QJsonObject body = QJsonDocument::fromJson(request.body).object();
        return body.contains("rules"_L1) || body.contains("notify"_L1);
    }
    return false;
}

// Whether the request would make another collector a secondary of this one: a machine that asks,
// or the owner's yes. A secondary is never copied from (docs/one-app.md, "Primary and secondary"),
// so neither counts there. Giving it up and taking it back stay.
bool makesASecondary(const HttpRequest &request)
{
    if (request.path == "/machines/this/secondary"_L1)
        return request.method == "POST";
    return request.method == "PUT" && request.path.startsWith("/machines/"_L1) &&
           request.path.endsWith("/secondary"_L1) &&
           QJsonDocument::fromJson(request.body).object().value("allow"_L1) == QJsonValue(true);
}

HttpResponse readOnly(const Successor &primary, const QString &message)
{
    return json(
        {{"error"_L1, "read_only"_L1}, {"message"_L1, message}, {"primary"_L1, primary.toJson()}},
        409);
}

// A change on a secondary of what it copies from `primary`, or a request to copy from it.
HttpResponse readOnly(const CollectorConfig::Primary &primary, bool isToCopy = false)
{
    const QString message =
        isToCopy ? u"this collector is a secondary of \"%1\", and a secondary is never copied "
                   "from: ask \"%1\""_s.arg(primary.name)
                 : u"this collector is a secondary: these settings are copied from \"%1\", and "
                   "are changed there"_s.arg(primary.name);
    return readOnly(Successor{primary.name, primary.fingerprint}, message);
}

// What a secondary's token still opens at a collector that stepped down: what its successor needs
// to fetch the last list of machines and the last marks made here, and to learn the answer. It
// takes no marks: those of another secondary go to the new primary.
bool opensAfterSteppingDown(const HttpRequest &request)
{
    const QString &path = request.path;
    return (request.method == "GET" &&
            (path == "/stream"_L1 || path == "/successors/machines"_L1 || path == "/marks"_L1)) ||
           (request.method == "PUT" && path == "/machines/this/collector"_L1) ||
           (request.method == "POST" && path == "/machines/this/primary"_L1);
}

// The middle of "/sessions/<middle>/history". Session IDs and projects can hold slashes.
std::optional<QString> between(const QString &path, QLatin1StringView start, QLatin1StringView end)
{
    if (path.size() <= start.size() + end.size() || !path.startsWith(start) || !path.endsWith(end))
        return std::nullopt;
    return path.sliced(start.size(), path.size() - start.size() - end.size());
}

} // namespace

Api::Api(Board &board, LiveStream &stream, Machines &machines, PairingDesk &pairing,
         ClaimDesk &claims, PhoneDesk &phones, ForgeSettings &forges, SettingsDesk &settings,
         StepDown &stepDown, const QString &name)
    : m_board(board),
      m_stream(stream),
      m_machines(machines),
      m_pairing(pairing),
      m_claims(claims),
      m_phones(phones),
      m_forges(forges),
      m_settings(settings),
      m_stepDown(stepDown),
      m_name(name),
      m_moves(machines)
{
}

HttpServer::Admission Api::admit(const RequestHead &head, const QHostAddress &from)
{
    const Access access = m_machines.accessOf(authorizationOf(head.headers), from.isLoopback());
    const bool isKnown = !access.isNone() && !isRefused(access);
    return {isKnown, isKnown ? kMaxBody : kMaxStrangersBody};
}

bool Api::isRefused(const Access &access) const
{
    // The one that took this collector's place learns the answer, and fetches the last list.
    if (m_stepDown.isSteppedDown() && access.copySettings)
        return false;
    return access.isOtherComputer && !m_settings.running().takesOthers();
}

HttpResponse Api::healthz(const HttpRequest &request)
{
    // It needs no token, and says so when there is one that does not work (any more).
    const QByteArray authorization = authorizationOf(request.headers);
    bool mayAskSuccessors = false;
    if (!authorization.isEmpty()) {
        const Access access = m_machines.accessOf(authorization, request.from.isLoopback());
        if (access.isNone())
            return unauthorized(access);
        if (m_stepDown.hasMovedFor(access))
            return moved(m_stepDown.movedTo());
        if (isRefused(access))
            return othersOff();
        mayAskSuccessors = mayCall(ApiCaller::SuccessorReader, access);
    }
    return byMethod(request, {{"GET", [this, mayAskSuccessors] {
                                   QJsonObject health{{"app"_L1, "highraven-collector"_L1},
                                                      {"version"_L1, QLatin1String(kVersion)},
                                                      {"protocol"_L1, protocolVersion()},
                                                      {"name"_L1, m_name}};
                                   // Which a machine asks for when it grows (docs/protocol.md,
                                   // "Moving to a new primary").
                                   if (mayAskSuccessors)
                                       health.insert("successors"_L1, successors().revision);
                                   // Whose computers may move here: none of it is secret.
                                   if (const auto replaced = replaces())
                                       health.insert("replaces"_L1, replaced->toJson());
                                   return json(health);
                               }}});
}

// Whoever asks has no token yet. CollectorPairing decides everything.
HttpResponse Api::pair(const HttpRequest &request)
{
    if (request.isTooLarge)
        return failure(413, "too_large"_L1, u"no message of pairing is that large"_s);
    return byMethod(request,
                    {{"POST", [&] {
                          const QJsonDocument message = QJsonDocument::fromJson(request.body);
                          if (!message.isObject()) {
                              return failure(400, "bad_request"_L1,
                                             u"the body is not a JSON object"_s);
                          }
                          const CollectorPairing::Answer answer =
                              m_pairing.answer(message.object(), request.from.isLoopback());
                          return json(answer.body, answer.status);
                      }}});
}

std::optional<CollectorConfig::Replaces> Api::replaces() const
{
    const CollectorConfig &running = m_settings.running();
    return running.isSecondary() ? std::nullopt : running.replaces;
}

// A computer of the primary that this one took the place of (docs/protocol.md, "A computer
// moving"). Whoever asks has no token here yet: MoveDesk decides everything.
HttpResponse Api::move(const HttpRequest &request)
{
    if (request.isTooLarge)
        return failure(413, "too_large"_L1, u"no move is that large"_s);
    return byMethod(
        request,
        {{"POST", [&] {
              const QJsonDocument message = QJsonDocument::fromJson(request.body);
              if (!message.isObject()) {
                  return failure(400, "bad_request"_L1, u"the body is not a JSON object"_s);
              }
              try {
                  const MoveDesk::Answer answer = m_moves.answer(message.object(), replaces());
                  return json(answer.body, answer.status);
              } catch (const StoreError &error) {
                  qWarning("the database failed: %s", qPrintable(error.message()));
                  return failure(500, "store"_L1, u"the collector's database failed: try again"_s);
              }
          }}});
}

HttpResponse Api::answer(const HttpRequest &request)
{
    if (request.path == "/healthz"_L1 && !request.isTooLarge)
        return healthz(request);
    if (request.path == "/pair"_L1)
        return pair(request);
    if (request.path == "/move"_L1)
        return move(request);

    const Access access =
        m_machines.accessOf(authorizationOf(request.headers), request.from.isLoopback());
    if (access.isNone())
        return unauthorized(access);
    // Before anything else, also before a secondary that takes no other computers: so they learn
    // where to go.
    if (m_stepDown.hasMovedFor(access))
        return moved(m_stepDown.movedTo());
    // However it came: a secondary listens on loopback alone then, which a forwarded port could
    // still reach.
    if (isRefused(access))
        return othersOff();
    bool isNumber = false;
    const int version = request.headers.value(kProtocolHeader).toInt(&isNumber);
    if (!isNumber || version < 1) {
        return failure(400, "bad_request"_L1,
                       u"the header %1 is missing"_s.arg(QLatin1String(kProtocolHeader)));
    }
    if (version > protocolVersion())
        return tooNew();
    if (request.isTooLarge)
        return failure(413, "too_large"_L1, u"the body has over 16 MB"_s);

    try {
        return route(request, access);
    } catch (const RequestError &error) {
        switch (error.kind()) {
        case RequestError::Kind::Invalid:
            return failure(400, "bad_request"_L1, error.message());
        case RequestError::Kind::NotFound:
            return failure(404, "not_found"_L1, error.message());
        case RequestError::Kind::Conflict:
            return failure(409, "conflict"_L1, error.message());
        case RequestError::Kind::Failed:
            return failure(500, "store"_L1, error.message());
        }
    } catch (const StoreError &error) {
        qWarning("the database failed: %s", qPrintable(error.message()));
        // The message can hold paths of this machine.
        return failure(500, "store"_L1, u"the collector's database failed"_s);
    }
    return noSuchPath(); // not reached
}

HttpResponse Api::route(const HttpRequest &request, const Access &access)
{
    const QString &path = request.path;
    // Who may ask what is in one table (collector/ApiRoutes.h), which a test goes through.
    const QList<ApiRoute> routes = apiRoutesOf(path);
    if (routes.isEmpty())
        return noSuchPath();
    const auto meant = std::ranges::find(routes, request.method, &ApiRoute::method);
    if (meant == routes.end()) {
        QByteArrayList known;
        for (const ApiRoute &route : routes)
            known.append(route.method);
        return wrongMethod(known);
    }
    if (!mayCall(meant->caller, access))
        return failure(403, "forbidden"_L1, u"this token does not allow that"_s);
    if (auto refused = refusedForNewPrimary(request, access))
        return std::move(*refused);
    const bool isForSuccessor =
        m_stepDown.isSteppedDown() && access.copySettings && opensAfterSteppingDown(request);
    if (const CollectorConfig &running = m_settings.running();
        running.isSecondary() && !isForSuccessor) {
        // Whoever asks: the app, the UI, or another computer. And a secondary is never copied
        // from, so there is no chain.
        if (access.copySettings || changesCopied(request))
            return readOnly(*running.primary);
        if (makesASecondary(request))
            return readOnly(*running.primary, true);
    }
    const bool isOfANotice = path.startsWith("/notices/"_L1);

    if (path == "/events"_L1)
        return byMethod(request, {{"POST", [&] { return addEvents(request, access); }}});
    if (path == "/stream"_L1)
        return byMethod(request, {{"GET", [&] { return openStream(request, access); }}});
    if (path == "/following"_L1)
        return byMethod(request, {{"PUT", [&] { return follow(request, access); }}});
    if (path == "/notices"_L1) {
        return byMethod(
            request,
            {{"GET", [&] {
                  const qint64 since = parameter(request, u"since"_s).toLongLong();
                  // As its stream has them (docs/collector.md, "Phones only when away").
                  if (access.view)
                      return json({{"notices"_L1, toJsonArray(m_board.phoneNoticesAfter(since))},
                                   {"newest"_L1, m_board.newestPhoneNoticeId()}});
                  return json({{"notices"_L1, toJsonArray(m_board.noticesAfter(since))},
                               {"newest"_L1, m_board.newestNoticeId()}});
              }}});
    }
    if (path == "/notices/handled"_L1)
        return byMethod(request, {{"POST", [&] { return handleNotices(request); }}});
    if (isOfANotice)
        return noticeRoute(request, access);
    if (path == "/activity"_L1) {
        return byMethod(request,
                        {{"GET", [&] {
                              return json(m_board
                                              .activity(parameter(request, u"before"_s),
                                                        pageSize(request), filterOf(request),
                                                        kindOf(request),
                                                        parameter(request, u"details"_s) == "1"_L1)
                                              .toJson());
                          }}});
    }
    if (path == "/hours"_L1) {
        return byMethod(request,
                        {{"GET", [&] {
                              const QString text = parameter(request, u"day"_s);
                              const QDate day = QDate::fromString(text, Qt::ISODate);
                              if (!text.isEmpty() && !day.isValid())
                                  refuse(u"\"day\" is not a day such as 2026-12-18"_s);
                              return json(
                                  m_board.hours(day, filterOf(request), countOf(request)).toJson());
                          }}});
    }
    if (path == "/sessions"_L1) {
        return byMethod(request,
                        {{"GET", [&] {
                              const bool all = parameter(request, u"archived"_s) == "1"_L1;
                              return json({{"sessions"_L1, toJsonArray(m_board.sessions(all))}});
                          }}});
    }
    if (path.startsWith("/sessions/"_L1))
        return sessionRoute(request);
    if (path == "/attention"_L1) {
        return byMethod(
            request, {{"GET", [&] { return json(m_board.attentionTable().choices().toJson()); }}});
    }
    if (path == "/categories"_L1 || path.startsWith("/categories/"_L1))
        return categoryRoute(request);
    if (path == "/accounts"_L1 || path.startsWith("/accounts/"_L1))
        return accountRoute(request);
    if (path == "/looks"_L1)
        return looksRoute(request);
    if (path == "/usage"_L1)
        return usageRoute(request, access);
    if (path == "/load"_L1)
        return loadRoute(request, access);
    if (path.startsWith("/projects/"_L1))
        return projectRoute(request);
    if (path == "/machines"_L1 || path.startsWith("/machines/"_L1))
        return machineRoute(request, access);
    if (path == "/pairing"_L1 || path.startsWith("/pairing/"_L1))
        return pairingRoute(request);
    if (path == "/forges"_L1 || path.startsWith("/forges/"_L1))
        return forgeRoute(request, access);
    if (path == "/settings"_L1 || path == "/settings/own"_L1)
        return settingsRoute(request, access);
    if (path == "/marks"_L1)
        return marksRoute(request, access);
    if (path == "/successors"_L1 || path == "/successors/machines"_L1)
        return successorRoute(request);
    return noSuchPath();
}

std::optional<HttpResponse> Api::refusedForNewPrimary(const HttpRequest &request,
                                                      const Access &access) const
{
    const auto newPrimary = m_stepDown.takesItsPlace();
    if (!newPrimary)
        return std::nullopt;
    if (m_stepDown.isSteppedDown() && access.copySettings && !opensAfterSteppingDown(request)) {
        return readOnly(*newPrimary,
                        u"this collector has stepped down for \"%1\", and is not copied from any "
                        "more: ask \"%1\""_s.arg(newPrimary->name));
    }
    // Its settings, whoever asks, and a secondary that it would make.
    const bool changesSettings = changesCopied(request) ||
                                 (request.path == "/settings"_L1 && request.method == "PUT") ||
                                 makesASecondary(request);
    if (!changesSettings)
        return std::nullopt;
    return readOnly(
        *newPrimary,
        m_stepDown.isSteppedDown()
            ? u"this collector has stepped down for \"%1\": its settings are "
              "changed there"_s.arg(newPrimary->name)
            : u"\"%1\" took the place of this collector: answer on this computer "
              "whether this one becomes its secondary, or is turned off"_s.arg(newPrimary->name));
}

// What this collector prepares for its secondaries to take its place (docs/protocol.md, "Moving to
// a new primary"). The router let only a secondary's token ask for the machines, and only on a
// primary.
HttpResponse Api::successorRoute(const HttpRequest &request)
{
    if (request.path == "/successors"_L1)
        return byMethod(request, {{"GET", [this] { return json(successors().toJson()); }}});
    return byMethod(
        request,
        {{"GET", [this] {
              return json(m_machines.successorMachines({m_name, m_pairing.fingerprint()}).toJson());
          }}});
}

// Only a primary has successors.
Successors Api::successors() const
{
    Successors successors = m_machines.successors();
    if (m_settings.running().isSecondary())
        successors.successors.clear();
    return successors;
}

HttpResponse Api::addEvents(const HttpRequest &request, const Access &access)
{
    const QJsonValue value = bodyOf(request).value("events"_L1);
    if (!value.isArray())
        refuse(u"\"events\" is not a list"_s);
    const QJsonArray sent = value.toArray();
    for (const auto &event : sent) {
        if (event["v"_L1].toInt() > protocolVersion())
            return tooNew();
    }
    QList<Event> events;
    QList<qsizetype> places; // of those in `sent`
    QMap<qsizetype, QString> errors;
    for (qsizetype i = 0; i < sent.size(); ++i) {
        QString error;
        std::optional<Event> event = Event::fromJson(sent.at(i).toObject(), &error);
        if (event && event->type == EventType::CiWaitEnd) {
            error = u"only the collector ends a wait on CI"_s;
            event.reset();
        }
        if (event) {
            events.append(std::move(*event));
            places.append(i);
            continue;
        }
        errors.insert(i, error);
    }
    const QMap<qsizetype, QString> notTaken =
        m_board.apply(events, senderOf(access, m_machines.list()));
    for (auto it = notTaken.begin(); it != notTaken.end(); ++it)
        errors.insert(places.at(it.key()), it.value());
    QJsonArray refused;
    for (auto it = errors.begin(); it != errors.end(); ++it) {
        QJsonObject refusal{{"index"_L1, it.key()}, {"error"_L1, it.value()}};
        put(refusal, "id"_L1, sent.at(it.key())["id"_L1].toString());
        refused.append(refusal);
    }
    return json({{"refused"_L1, refused}});
}

// Which machine shows it. Answered at once: a machine that is to wait asks again.
HttpResponse Api::noticeRoute(const HttpRequest &request, const Access &access)
{
    const auto number = between(request.path, "/notices/"_L1, "/claim"_L1);
    bool isNumber = false;
    const qint64 id = number ? number->toLongLong(&isNumber) : 0;
    if (!isNumber || id <= 0)
        return noSuchPath();
    return byMethod(
        request, {{"POST", [&] {
                       const QJsonObject body = bodyOf(request);
                       ClaimDesk::Claim claim{access.machine, std::nullopt, false};
                       if (const QJsonValue idle = body.value("idle_ms"_L1); !idle.isUndefined()) {
                           const qint64 since = idle.toInteger(-1);
                           if (since < 0)
                               refuse(u"\"idle_ms\" is not a number of milliseconds"_s);
                           claim.idle = std::min(std::chrono::milliseconds(since), kLongestIdle);
                       }
                       if (const QJsonValue shown = body.value("shown"_L1); !shown.isUndefined()) {
                           if (!shown.isBool())
                               refuse(u"\"shown\" is not true or false"_s);
                           claim.shown = shown.toBool();
                       }
                       // Only for a notice that there is, so nobody can fill the desk with others.
                       const std::optional<Notice> notice = m_board.notice(id);
                       if (!notice) {
                           throw RequestError(RequestError::Kind::NotFound,
                                              u"there is no such notice"_s);
                       }
                       // Somebody has dealt with it on another device meanwhile.
                       if (m_board.isNoticeHandled(id))
                           return json({{"show"_L1, false}});
                       // The setting has changed since the machine got it.
                       if (!notice->mustClaim)
                           return json({{"show"_L1, !claim.shown}});
                       const ClaimDesk::Verdict verdict = m_claims.claim(id, claim);
                       m_phones.claimed(id, claim.idle);
                       if (verdict.wait)
                           return json({{"wait_ms"_L1, qint64(verdict.wait->count())}});
                       return json({{"show"_L1, verdict.show}});
                   }}});
}

// The user has dealt with some notices on the device that asks, or with a session. One that is not
// there any more is no error: the device cannot know.
HttpResponse Api::handleNotices(const HttpRequest &request)
{
    const QJsonObject body = bodyOf(request);
    const QJsonValue notices = body.value("notices"_L1);
    const QJsonValue session = body.value("session"_L1);
    if (notices.isUndefined() == session.isUndefined())
        refuse(u"the body has not one of \"notices\" and \"session\""_s);
    if (session.isUndefined()) {
        const QJsonArray sent = notices.toArray();
        if (!notices.isArray() || sent.size() > kMaxHandled)
            refuse(u"\"notices\" is not a list of at most %1"_s.arg(kMaxHandled));
        QList<qint64> ids;
        for (const QJsonValue &id : sent) {
            if (id.toInteger() <= 0)
                refuse(u"\"notices\" has something that is no ID"_s);
            ids.append(id.toInteger());
        }
        m_board.handleNotices(ids);
    } else {
        if (session.toString().isEmpty())
            refuse(u"\"session\" is not the ID of a session"_s);
        m_board.handleNoticesOf(session.toString());
    }
    return nothing();
}

HttpResponse Api::openStream(const HttpRequest &request, const Access &access)
{
    if (m_stream.hasEnded())
        return failure(503, "stopping"_L1, u"the collector is stopping"_s);
    if (!m_stream.hasRoomFor(access.machine)) {
        return failure(503, "too_many_streams"_L1,
                       u"this computer has %1 streams open already"_s.arg(LiveStream::kMaxOfOne));
    }
    const QString only = parameter(request, u"only"_s);
    const bool onlyNotices = only == "notices"_L1;
    if (!only.isEmpty() && !onlyNotices)
        refuse(u"\"only\" is not \"notices\""_s);
    if (onlyNotices && access.copySettings)
        return failure(403, "forbidden"_L1, u"this token does not allow that"_s);
    std::optional<qint64> lastNotice;
    bool isNumber = false;
    const qint64 last = request.headers.value("Last-Event-ID").toLongLong(&isNumber);
    if (isNumber && last >= 0)
        lastNotice = last;
    HttpResponse response;
    response.stream = [this, access, lastNotice, onlyNotices](HttpStream *stream) {
        m_stream.add(stream, access, lastNotice, onlyNotices);
    };
    return response;
}

// For as long as a stream of the same token is open (docs/protocol.md, "Following").
HttpResponse Api::follow(const HttpRequest &request, const Access &access)
{
    const QJsonValue following = bodyOf(request).value("following"_L1);
    if (!following.isBool())
        refuse(u"\"following\" is not true or false"_s);
    if (!m_stream.follow(access, following.toBool()))
        return failure(409, "no_stream"_L1, u"this token has no stream open to follow with"_s);
    return nothing();
}

HttpResponse Api::sessionRoute(const HttpRequest &request)
{
    constexpr auto kSessions = "/sessions/"_L1;
    if (const auto id = between(request.path, kSessions, "/history"_L1)) {
        return byMethod(request,
                        {{"GET", [&] {
                              return json(m_board
                                              .history(*id, parameter(request, u"before"_s),
                                                       pageSize(request),
                                                       parameter(request, u"details"_s) == "1"_L1)
                                              .toJson());
                          }}});
    }
    if (const auto id = between(request.path, kSessions, "/archived"_L1)) {
        return byMethod(request, {{"PUT", [&] {
                                       const QJsonValue archived =
                                           bodyOf(request).value("archived"_L1);
                                       if (!archived.isBool())
                                           refuse(u"\"archived\" is not true or false"_s);
                                       m_board.setArchived(*id, archived.toBool());
                                       return nothing();
                                   }}});
    }
    if (const auto id = between(request.path, kSessions, "/aside"_L1)) {
        return byMethod(request, {{"PUT", [&] {
                                       // null takes it back.
                                       const QJsonValue wait = bodyOf(request).value("wait"_L1);
                                       if (!wait.isNull() && wait.toString().isEmpty())
                                           refuse(u"\"wait\" is not what a session waits for"_s);
                                       m_board.setAside(*id, wait.toString());
                                       return nothing();
                                   }}});
    }
    if (const auto id = between(request.path, kSessions, "/attention"_L1)) {
        return byMethod(request, {{"PUT", [&] {
                                       const QJsonObject body = bodyOf(request);
                                       const auto level = textIn(body, "level"_L1);
                                       if (!level)
                                           refuse(u"\"level\" is missing"_s);
                                       m_board.setAttention(*id, *level, textIn(body, "note"_L1));
                                       return nothing();
                                   }}});
    }
    if (const auto id = between(request.path, kSessions, "/switches"_L1)) {
        return byMethod(request,
                        {{"PUT", [&] {
                              const QJsonObject body = bodyOf(request);
                              QMap<QString, bool> switches;
                              for (auto it = body.begin(); it != body.end(); ++it) {
                                  if (!it.value().isBool()) {
                                      refuse(u"\"%1\" is not true or false"_s.arg(it.key()));
                                  }
                                  switches.insert(it.key(), it.value().toBool());
                              }
                              m_board.setSwitches(*id, switches);
                              return nothing();
                          }}});
    }
    if (const auto id = between(request.path, kSessions, "/category"_L1)) {
        return byMethod(request, {{"PUT", [&] {
                                       // null follows the project again, 0 is Uncategorized.
                                       const QJsonValue value =
                                           bodyOf(request).value("category"_L1);
                                       std::optional<qint64> category;
                                       if (!value.isNull())
                                           category = idIn(value);
                                       m_board.setSessionCategory(*id, category);
                                       return nothing();
                                   }}});
    }
    if (const auto id = between(request.path, kSessions, "/title"_L1)) {
        return byMethod(request, {{"PUT", [&] {
                                       // null is the agent's own title again.
                                       const QJsonValue title = bodyOf(request).value("title"_L1);
                                       if (!title.isNull() && !title.isString())
                                           refuse(u"\"title\" is not a text or null"_s);
                                       if (title.isNull())
                                           m_board.restoreTitle(*id);
                                       else
                                           m_board.setTitle(*id, title.toString());
                                       return nothing();
                                   }}});
    }
    if (const auto id = between(request.path, kSessions, ""_L1)) {
        return byMethod(request, {{"GET", [&] { return json(m_board.session(*id).toJson()); }}});
    }
    return noSuchPath();
}

// A secondary's marks of the sessions of its computer (docs/protocol.md, "Marks"). The router let
// only its token in, and only on a primary.
HttpResponse Api::marksRoute(const HttpRequest &request, const Access &access)
{
    QString machine;
    for (const Machine &paired : m_machines.list()) {
        if (paired.id == access.machine)
            machine = paired.name;
    }
    return byMethod(
        request,
        {{"GET",
          [&] {
              const QString text = parameter(request, u"since"_s);
              bool isNumber = text.isEmpty();
              const qint64 since = isNumber ? 0 : text.toLongLong(&isNumber);
              if (!isNumber || since < 0)
                  refuse(u"\"since\" is not the number of a change"_s);
              const Board::MarksPage page = m_board.marksAfter(since, machine);
              return json({{"marks"_L1, toJsonArray(page.marks)}, {"newest"_L1, page.newest}});
          }},
         {"POST", [&] {
              const QJsonValue value = bodyOf(request).value("marks"_L1);
              if (!value.isArray())
                  refuse(u"\"marks\" is not a list"_s);
              if (value.toArray().size() > SessionMark::kMostInRequest)
                  refuse(u"\"marks\" has too many entries"_s);
              QList<SessionMark> marks;
              for (const auto &entry : value.toArray()) {
                  QString error;
                  const QList<SessionMark> read = SessionMark::fromJson(entry.toObject(), &error);
                  if (read.isEmpty())
                      refuse(error);
                  marks.append(read);
              }
              return json({{"unknown"_L1, QJsonArray::fromStringList(
                                              m_board.takeSecondaryMarks(marks, machine))}});
          }}});
}

HttpResponse Api::categoryRoute(const HttpRequest &request)
{
    if (request.path == "/categories"_L1) {
        return byMethod(request,
                        {{"GET", [&] { return json(m_board.categories().toJson()); }},
                         {"POST", [&] {
                              const QJsonObject body = bodyOf(request);
                              return json(
                                  m_board
                                      .addCategory(textIn(body, "name"_L1).value_or(QString()),
                                                   textIn(body, "colour"_L1).value_or(QString()))
                                      .toJson(),
                                  201);
                          }}});
    }
    if (request.path == "/categories/order"_L1) {
        return byMethod(request, {{"PUT", [&] {
                                       const QJsonArray array =
                                           bodyOf(request).value("ids"_L1).toArray();
                                       QList<qint64> ids;
                                       for (const auto &value : array)
                                           ids.append(idIn(value));
                                       m_board.orderCategories(ids);
                                       return nothing();
                                   }}});
    }
    bool isNumber = false;
    const qint64 id = request.path.sliced("/categories/"_L1.size()).toLongLong(&isNumber);
    if (!isNumber)
        return noSuchPath();
    return byMethod(request, {{"PATCH",
                               [&] {
                                   const QJsonObject body = bodyOf(request);
                                   return json(m_board
                                                   .updateCategory(id, textIn(body, "name"_L1),
                                                                   textIn(body, "colour"_L1))
                                                   .toJson());
                               }},
                              {"DELETE", [&] {
                                   m_board.deleteCategory(id);
                                   return nothing();
                               }}});
}

HttpResponse Api::accountRoute(const HttpRequest &request)
{
    if (request.path == "/accounts"_L1) {
        return byMethod(
            request,
            {{"GET", [&] { return json({{"accounts"_L1, toJsonArray(m_board.accounts())}}); }}});
    }
    const auto id = between(request.path, "/accounts/"_L1, "/name"_L1);
    if (!id)
        return noSuchPath();
    return byMethod(request, {{"PUT", [&] {
                                   const auto name = textIn(bodyOf(request), "name"_L1);
                                   if (!name)
                                       refuse(u"\"name\" is missing"_s);
                                   m_board.setAccountName(*id, *name);
                                   return nothing();
                               }}});
}

HttpResponse Api::looksRoute(const HttpRequest &request)
{
    return byMethod(request,
                    {{"GET", [&] { return json({{"looks"_L1, m_board.looks().toJson()}}); }},
                     {"PUT", [&] {
                          QString error;
                          const auto chosen = ChosenLook::fromJson(bodyOf(request), error);
                          if (!chosen)
                              refuse(error);
                          m_board.setLook(*chosen);
                          return nothing();
                      }}});
}

// docs/protocol.md, "Account usage".
HttpResponse Api::usageRoute(const HttpRequest &request, const Access &access)
{
    return byMethod(
        request,
        {{"GET", [&] { return json({{"usage"_L1, toJsonArray(m_board.usage().current())}}); }},
         {"POST", [&] {
              const QJsonValue value = bodyOf(request).value("readings"_L1);
              const QJsonArray sent = value.toArray();
              if (!value.isArray() || sent.size() > UsageReading::kMostInRequest) {
                  refuse(u"\"readings\" is not a list of at most %1"_s.arg(
                      UsageReading::kMostInRequest));
              }
              QList<UsageReading> readings;
              for (const auto &one : sent) {
                  QString error;
                  const auto reading = UsageReading::checked(one.toObject(), error);
                  if (!reading)
                      refuse(error);
                  readings.append(*reading);
              }
              m_board.usage().take(readings, access.machine,
                                   senderOf(access, m_machines.list()).name);
              return nothing();
          }}});
}

// docs/protocol.md, "Computer load".
HttpResponse Api::loadRoute(const HttpRequest &request, const Access &access)
{
    return byMethod(
        request,
        {{"GET", [&] { return json({{"load"_L1, toJsonArray(m_board.loads().withHistory())}}); }},
         {"POST", [&] {
              QString error;
              const auto load = MachineLoad::checked(bodyOf(request), error);
              if (!load)
                  refuse(error);
              if (access.machine == 0)
                  refuse(u"the token is not of a computer"_s);
              m_board.loads().take(*load, access.machine, senderOf(access, m_machines.list()).name);
              return nothing();
          }}});
}

HttpResponse Api::projectRoute(const HttpRequest &request)
{
    const auto project = between(request.path, "/projects/"_L1, "/category"_L1);
    if (!project)
        return noSuchPath();
    return byMethod(request, {{"PUT", [&] {
                                   // null has no default any more.
                                   const QJsonValue value = bodyOf(request).value("category"_L1);
                                   m_board.setProjectCategory(*project,
                                                              value.isNull() ? 0 : idIn(value));
                                   return nothing();
                               }}});
}

HttpResponse Api::machineRoute(const HttpRequest &request, const Access &access)
{
    if (request.path == "/machines"_L1) {
        return byMethod(request, {{"GET", [&] {
                                       QList<Machine> machines = m_machines.list(access.machine);
                                       m_stepDown.mark(machines);
                                       QJsonObject list{{"machines"_L1, toJsonArray(machines)}};
                                       // Those of the primary that this one took the place of,
                                       // which have not moved here yet (docs/protocol.md, "A
                                       // computer moving").
                                       if (const QList<Machine> waiting = m_machines.waiting();
                                           !waiting.isEmpty() && replaces())
                                           list.insert("waiting"_L1, toJsonArray(waiting));
                                       return json(list);
                                   }}});
    }
    if (const auto position = between(request.path, "/machines/waiting/"_L1, ""_L1)) {
        bool isNumber = false;
        const qint64 id = position->toLongLong(&isNumber);
        if (!isNumber || id <= 0)
            return noSuchPath();
        return byMethod(request, {{"DELETE", [&] {
                                       if (!m_machines.forgetWaiting(id)) {
                                           throw RequestError(RequestError::Kind::NotFound,
                                                              u"there is no such machine"_s);
                                       }
                                       return nothing();
                                   }}});
    }
    if (request.path == "/machines/this/collector"_L1) {
        // A secondary names its collector's key as it opens each copy (docs/protocol.md, "Moving
        // to a new primary"). Nothing proves that it holds the key, and nothing needs to: every
        // computer checks the key before it sends anything there.
        return byMethod(request, {{"PUT", [&] {
                                       const auto collector = Successor::fromJson(bodyOf(request));
                                       if (!collector) {
                                           refuse(u"no \"name\" and \"fingerprint\""_s);
                                       }
                                       // The revision grew one last time.
                                       if (m_stepDown.isSteppedDown())
                                           return nothing();
                                       if (!m_machines.nameCollector(access.machine, *collector)) {
                                           throw RequestError(RequestError::Kind::NotFound,
                                                              u"there is no such machine"_s);
                                       }
                                       return nothing();
                                   }}});
    }
    if (const auto which = between(request.path, "/machines/"_L1, "/secondary"_L1))
        return secondaryRoute(request, access, *which);
    if (const auto which = between(request.path, "/machines/"_L1, "/primary"_L1))
        return primaryRoute(request, access, *which);
    const QString name = request.path.sliced("/machines/"_L1.size());
    bool isNumber = false;
    // A machine does not know its own ID, and says "this" to leave.
    const qint64 id = name == "this"_L1 ? access.machine : name.toLongLong(&isNumber);
    if (id == 0)
        return noSuchPath();
    return byMethod(request, {{"DELETE", [&] {
                                   // Without it the sessions of that computer would stop, and
                                   // whoever is there would have to put it right.
                                   if (access.isOtherComputer && m_machines.isLocal(id)) {
                                       return failure(
                                           403, "forbidden"_L1,
                                           u"the collector's own computer is only removed there"_s);
                                   }
                                   if (!m_machines.remove(id)) {
                                       throw RequestError(RequestError::Kind::NotFound,
                                                          u"there is no such machine"_s);
                                   }
                                   return nothing();
                               }}});
}

// A secondary's token (docs/protocol.md, "A secondary's token"): the machine asks for it or gives
// it up, and the owner says yes or takes it back.
HttpResponse Api::secondaryRoute(const HttpRequest &request, const Access &access,
                                 const QString &which)
{
    const auto noSuchMachine = [] {
        return RequestError(RequestError::Kind::NotFound, u"there is no such machine"_s);
    };
    if (which == "this"_L1) {
        return byMethod(
            request,
            {{"POST",
              [&] {
                  const auto answer = m_machines.askSecondary(access.machine);
                  if (!answer)
                      throw noSuchMachine();
                  QJsonObject state{{"state"_L1, answer->isAllowed ? "allowed"_L1 : "asked"_L1}};
                  if (answer->isAllowed) {
                      state.insert("collector_token"_L1, QString::fromLatin1(answer->token));
                  }
                  return json(state);
              }},
             {"DELETE", [&] {
                  if (!m_machines.allowSecondary(access.machine, false))
                      throw noSuchMachine();
                  return nothing();
              }}});
    }
    bool isNumber = false;
    const qint64 id = which.toLongLong(&isNumber);
    if (!isNumber || id <= 0)
        return noSuchPath();
    return byMethod(request, {{"PUT", [&] {
                                   const QJsonValue allow = bodyOf(request).value("allow"_L1);
                                   if (!allow.isBool())
                                       refuse(u"\"allow\" is not true or false"_s);
                                   if (m_machines.isViewer(id))
                                       refuseSecondaryViewer();
                                   const auto machine =
                                       m_machines.allowSecondary(id, allow.toBool());
                                   if (!machine)
                                       throw noSuchMachine();
                                   return json(machine->toJson());
                               }}});
}

// Stepping down (docs/protocol.md, "Stepping down"): a secondary asks for this collector's place,
// and its owner answers.
HttpResponse Api::primaryRoute(const HttpRequest &request, const Access &access,
                               const QString &which)
{
    if (which == "this"_L1) {
        return byMethod(request, {{"POST", [&] {
                                       const QJsonObject body = bodyOf(request);
                                       const QJsonValue value = body.value("since"_L1);
                                       std::optional<Time> since;
                                       if (value.isString())
                                           since = timeFromText(value.toString());
                                       if ((!value.isNull() && !value.isString()) ||
                                           (since && !isSet(*since))) {
                                           refuse(u"\"since\" is not null or a time"_s);
                                       }
                                       return json(m_stepDown.ask(access.machine, since).toJson());
                                   }}});
    }
    bool isNumber = false;
    const qint64 id = which.toLongLong(&isNumber);
    if (!isNumber || id <= 0)
        return noSuchPath();
    return byMethod(
        request,
        {{"PUT", [&] {
              const QJsonObject body = bodyOf(request);
              const QJsonValue allow = body.value("allow"_L1);
              const QJsonValue then = body.value("then"_L1);
              if (!allow.isBool())
                  refuse(u"\"allow\" is not true or false"_s);
              if (allow.toBool() && then != QJsonValue("secondary"_L1) &&
                  then != QJsonValue("off"_L1))
                  refuse(u"\"then\" is not \"secondary\" or \"off\""_s);
              QList<Machine> machines = m_machines.list();
              const auto machine = std::ranges::find(machines, id, &Machine::id);
              if (machine == machines.end()) {
                  throw RequestError(RequestError::Kind::NotFound, u"there is no such machine"_s);
              }
              m_stepDown.answer(id, allow.toBool(),
                                then == QJsonValue("secondary"_L1) ? StepDown::Then::Secondary
                                                                   : StepDown::Then::Off);
              m_stepDown.mark(machines);
              return json(machine->toJson());
          }}});
}

HttpResponse Api::pairingRoute(const HttpRequest &request)
{
    // A secondary is never copied from: a machine that asks to work as one is paired as any other,
    // and its owner sees no tick for it.
    const bool givesSecondaries = !m_settings.running().isSecondary();
    const auto state = [this, givesSecondaries] {
        PairingState now = m_pairing.state();
        now.request.asksSecondary = now.request.asksSecondary && givesSecondaries;
        return json(now.toJson());
    };
    if (request.path == "/pairing"_L1) {
        return byMethod(request, {{"GET", state},
                                  {"POST",
                                   [&] {
                                       // Its own computer pairs by itself, without this.
                                       if (!m_settings.running().takesOthers())
                                           refusePairingOthers();
                                       m_pairing.open();
                                       return state();
                                   }},
                                  {"DELETE", [&] {
                                       m_pairing.close();
                                       return state();
                                   }}});
    }
    const QString id = request.path.sliced("/pairing/"_L1.size());
    return byMethod(request, {{"PUT", [&] {
                                   const QJsonObject body = bodyOf(request);
                                   const QJsonValue allow = body.value("allow"_L1);
                                   const QJsonValue secondary = body.value("secondary"_L1);
                                   if (!allow.isBool())
                                       refuse(u"\"allow\" is not true or false"_s);
                                   if (!secondary.isUndefined() && !secondary.isBool())
                                       refuse(u"\"secondary\" is not true or false"_s);
                                   const bool done = allow.toBool()
                                                         ? m_pairing.allow(id, secondary.toBool() &&
                                                                                   givesSecondaries)
                                                         : m_pairing.refuse(id);
                                   if (!done) {
                                       throw RequestError(RequestError::Kind::NotFound,
                                                          u"that request is over"_s);
                                   }
                                   return state();
                               }}});
}

// Only /forges/access gives the tokens themselves (docs/protocol.md, "The tokens for a paired
// computer").
HttpResponse Api::forgeRoute(const HttpRequest &request, const Access &access)
{
    if (request.path == "/forges"_L1) {
        return byMethod(request,
                        {{"GET", [&] {
                              return json({{"troubles"_L1, toJsonArray(m_board.forgeTroubles())}});
                          }}});
    }
    if (request.path == "/forges/access"_L1) {
        return byMethod(request,
                        {{"GET", [&] {
                              // Its primary's owner did not pair those computers.
                              if (m_settings.running().isSecondary() && access.isOtherComputer) {
                                  return failure(403, "forbidden"_L1,
                                                 u"a secondary gives no tokens"_s);
                              }
                              return json({{"forges"_L1, m_forges.copies()}});
                          }}});
    }
    const auto tokens = [this](int status = 200) {
        return json({{"tokens"_L1, toJsonArray(m_forges.tokens())}}, status);
    };
    const auto noteChange = [this] { m_settings.noteChange(); };
    if (request.path == "/forges/tokens"_L1) {
        return byMethod(request, {{"GET", [&] { return tokens(); }},
                                  {"POST", [&] {
                                       m_forges.add(bodyOf(request), access.isOtherComputer);
                                       noteChange();
                                       return tokens(201);
                                   }}});
    }
    const auto id = between(request.path, "/forges/tokens/"_L1, ""_L1);
    if (!id)
        return noSuchPath();
    return byMethod(request, {{"PUT",
                               [&] {
                                   m_forges.change(*id, bodyOf(request), access.isOtherComputer);
                                   noteChange();
                                   return tokens();
                               }},
                              {"DELETE", [&] {
                                   m_forges.remove(*id);
                                   noteChange();
                                   return tokens();
                               }}});
}

HttpResponse Api::settingsRoute(const HttpRequest &request, const Access &access)
{
    if (request.path == "/settings"_L1) {
        return byMethod(request, {{"GET",
                                   [&] {
                                       QJsonObject settings = m_settings.shared().toJson();
                                       // Only to a secondary, and only here (docs/protocol.md,
                                       // "A secondary's token").
                                       if (access.copySettings) {
                                           settings.insert("forges"_L1, m_forges.copies());
                                           settings.insert("forges_of_others"_L1,
                                                           m_forges.placesOfOthers());
                                       }
                                       return json(settings);
                                   }},
                                  {"PUT", [&] {
                                       const QJsonObject body = bodyOf(request);
                                       // Where ntfy sends is what leaves the network: only the
                                       // collector's own user says it.
                                       if (body.contains("ntfy"_L1) && !access.openPairing) {
                                           return failure(403, "forbidden"_L1,
                                                          u"only its owner changes \"ntfy\""_s);
                                       }
                                       return json(m_settings.changeShared(body).toJson());
                                   }}});
    }
    return byMethod(
        request, {{"GET", [&] { return json(m_settings.own().toJson()); }},
                  {"PUT", [&] { return json(m_settings.changeOwn(bodyOf(request)).toJson()); }}});
}

} // namespace highraven
