#include "collector/ApiRoutes.h"

namespace highraven
{

using namespace Qt::StringLiterals;

const QList<ApiRoute> &apiRoutes()
{
    using enum ApiCaller;
    static const QList<ApiRoute> routes{
        {"GET", u"/healthz"_s, Anyone},
        {"POST", u"/pair"_s, Anyone},
        {"POST", u"/move"_s, Anyone},
        {"POST", u"/events"_s, EventSender},
        {"GET", u"/stream"_s, StreamReader},
        {"PUT", u"/following"_s, Viewer},
        {"GET", u"/notices"_s, NoticeReader},
        {"POST", u"/notices/handled"_s, Viewer},
        {"POST", u"/notices/{id}/claim"_s, NoticeClaimer},
        {"GET", u"/activity"_s, Viewer},
        {"GET", u"/hours"_s, Viewer},
        {"GET", u"/sessions"_s, Viewer},
        {"GET", u"/sessions/{id}/history"_s, Viewer},
        {"PUT", u"/sessions/{id}/archived"_s, Viewer},
        {"PUT", u"/sessions/{id}/aside"_s, Viewer},
        {"PUT", u"/sessions/{id}/attention"_s, Viewer},
        {"PUT", u"/sessions/{id}/switches"_s, Viewer},
        {"PUT", u"/sessions/{id}/category"_s, Viewer},
        {"PUT", u"/sessions/{id}/title"_s, Viewer},
        {"GET", u"/sessions/{id}"_s, Viewer},
        {"GET", u"/attention"_s, Viewer},
        {"GET", u"/categories"_s, Viewer},
        {"POST", u"/categories"_s, Everything},
        {"PUT", u"/categories/order"_s, Everything},
        {"PATCH", u"/categories/{id}"_s, Everything},
        {"DELETE", u"/categories/{id}"_s, Everything},
        {"GET", u"/accounts"_s, Viewer},
        {"PUT", u"/accounts/{id}/name"_s, Everything},
        {"GET", u"/looks"_s, Viewer},
        {"PUT", u"/looks"_s, Viewer},
        {"GET", u"/usage"_s, Viewer},
        {"POST", u"/usage"_s, EventSender},
        {"GET", u"/load"_s, Everything},
        {"POST", u"/load"_s, EventSender},
        {"PUT", u"/projects/{project}/category"_s, Everything},
        {"GET", u"/machines"_s, Everything},
        {"PUT", u"/machines/this/collector"_s, Secondary},
        {"POST", u"/machines/this/secondary"_s, Machine},
        {"DELETE", u"/machines/this/secondary"_s, Machine},
        {"PUT", u"/machines/{id}/secondary"_s, Owner},
        // Stepping down (docs/protocol.md, "Stepping down"): before the next, which would take it.
        {"POST", u"/machines/this/primary"_s, Secondary},
        {"PUT", u"/machines/{id}/primary"_s, Owner},
        {"DELETE", u"/machines/waiting/{id}"_s, Everything},
        // Itself, which is all that a viewer may remove: before the next, which would take it.
        {"DELETE", u"/machines/this"_s, Viewer},
        {"DELETE", u"/machines/{id}"_s, Everything},
        {"GET", u"/pairing"_s, Owner},
        {"POST", u"/pairing"_s, Owner},
        {"DELETE", u"/pairing"_s, Owner},
        {"PUT", u"/pairing/{id}"_s, Owner},
        {"GET", u"/forges"_s, Viewer},
        {"GET", u"/forges/access"_s, Everything},
        {"GET", u"/forges/tokens"_s, Everything},
        {"POST", u"/forges/tokens"_s, Everything},
        {"PUT", u"/forges/tokens/{id}"_s, Everything},
        {"DELETE", u"/forges/tokens/{id}"_s, Everything},
        {"GET", u"/settings"_s, SettingsReader},
        {"PUT", u"/settings"_s, Everything},
        {"GET", u"/settings/own"_s, Owner},
        {"PUT", u"/settings/own"_s, Owner},
        {"GET", u"/marks"_s, Secondary},
        {"POST", u"/marks"_s, Secondary},
        {"GET", u"/successors"_s, SuccessorReader},
        {"GET", u"/successors/machines"_s, Secondary},
    };
    return routes;
}

bool fitsPath(const QString &pattern, const QString &path)
{
    const qsizetype open = pattern.indexOf(u'{');
    if (open < 0)
        return path == pattern;
    const QStringView start = QStringView(pattern).first(open);
    const QStringView end = QStringView(pattern).sliced(pattern.indexOf(u'}', open) + 1);
    return path.size() > start.size() + end.size() && path.startsWith(start) && path.endsWith(end);
}

QList<ApiRoute> apiRoutesOf(const QString &path)
{
    QList<ApiRoute> fitting;
    for (const ApiRoute &route : apiRoutes()) {
        if (fitting.isEmpty() ? fitsPath(route.path, path) : route.path == fitting.first().path)
            fitting.append(route);
    }
    return fitting;
}

bool mayCall(ApiCaller caller, const Access &access)
{
    switch (caller) {
    case ApiCaller::Anyone:
        return true;
    case ApiCaller::EventSender:
        return access.sendEvents;
    case ApiCaller::NoticeReader:
        return access.readNotices || access.view;
    case ApiCaller::NoticeClaimer:
        return access.claimNotices();
    case ApiCaller::StreamReader:
        return access.readNotices || access.copySettings || access.view;
    case ApiCaller::SettingsReader:
        return access.everything || access.copySettings;
    case ApiCaller::Everything:
        return access.everything;
    case ApiCaller::Viewer:
        return access.everything || access.view;
    case ApiCaller::Machine:
        return access.everything && access.machine != 0;
    case ApiCaller::Owner:
        return access.openPairing;
    case ApiCaller::Secondary:
        return access.copySettings;
    case ApiCaller::SuccessorReader:
        return access.readNotices;
    }
    return false;
}

} // namespace highraven
