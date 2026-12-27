#pragma once

#include "collector/Access.h"
#include "collector/HttpServer.h"
#include "collector/MoveDesk.h"
#include "paired/Successors.h"

#include <QJsonObject>

#include <optional>

namespace highraven
{

class Board;
class ClaimDesk;
class ForgeSettings;
class LiveStream;
class Machines;
class PairingDesk;
class PhoneDesk;
class SettingsDesk;
class StepDown;

// The collector's API (docs/protocol.md, "API"): from a request to the board and back.
class Api
{
public:
    // `name` is the collector's.
    Api(Board &board, LiveStream &stream, Machines &machines, PairingDesk &pairing,
        ClaimDesk &claims, PhoneDesk &phones, ForgeSettings &forges, SettingsDesk &settings,
        StepDown &stepDown, const QString &name);

    // How much the caller of a request may send with it.
    HttpServer::Admission admit(const RequestHead &head, const QHostAddress &from);
    HttpResponse answer(const HttpRequest &request);

private:
    HttpResponse healthz(const HttpRequest &request);
    // Another computer's token at a secondary that takes no other computers now.
    bool isRefused(const Access &access) const;
    HttpResponse pair(const HttpRequest &request);
    HttpResponse move(const HttpRequest &request);
    // What this collector replaces, when its computers may move here.
    std::optional<CollectorConfig::Replaces> replaces() const;
    HttpResponse route(const HttpRequest &request, const Access &access);
    HttpResponse addEvents(const HttpRequest &request, const Access &access);
    HttpResponse noticeRoute(const HttpRequest &request, const Access &access);
    HttpResponse handleNotices(const HttpRequest &request);
    HttpResponse openStream(const HttpRequest &request, const Access &access);
    HttpResponse follow(const HttpRequest &request, const Access &access);
    HttpResponse sessionRoute(const HttpRequest &request);
    HttpResponse categoryRoute(const HttpRequest &request);
    HttpResponse accountRoute(const HttpRequest &request);
    HttpResponse looksRoute(const HttpRequest &request);
    HttpResponse usageRoute(const HttpRequest &request, const Access &access);
    HttpResponse loadRoute(const HttpRequest &request, const Access &access);
    HttpResponse projectRoute(const HttpRequest &request);
    HttpResponse machineRoute(const HttpRequest &request, const Access &access);
    HttpResponse successorRoute(const HttpRequest &request);
    Successors successors() const;
    HttpResponse secondaryRoute(const HttpRequest &request, const Access &access,
                                const QString &which);
    HttpResponse primaryRoute(const HttpRequest &request, const Access &access,
                              const QString &which);
    // What a collector that steps down, or is told that another took its place, refuses
    // (docs/protocol.md, "Stepping down"). Nothing for the rest.
    std::optional<HttpResponse> refusedForNewPrimary(const HttpRequest &request,
                                                     const Access &access) const;
    HttpResponse pairingRoute(const HttpRequest &request);
    HttpResponse forgeRoute(const HttpRequest &request, const Access &access);
    HttpResponse settingsRoute(const HttpRequest &request, const Access &access);
    HttpResponse marksRoute(const HttpRequest &request, const Access &access);

    Board &m_board;
    LiveStream &m_stream;
    Machines &m_machines;
    PairingDesk &m_pairing;
    ClaimDesk &m_claims;
    PhoneDesk &m_phones;
    ForgeSettings &m_forges;
    SettingsDesk &m_settings;
    StepDown &m_stepDown;
    const QString m_name;
    MoveDesk m_moves;
};

} // namespace highraven
