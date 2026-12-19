#pragma once

#include "collector/Access.h"
#include "collector/HttpServer.h"

#include <QJsonObject>

namespace highraven
{

class Board;
class LiveStream;

// The collector's API (docs/protocol.md, "API"): from a request to the board and back.
class Api
{
public:
    Api(Board &board, LiveStream &stream, AccessList accessList);

    HttpResponse answer(const HttpRequest &request);

private:
    HttpResponse route(const HttpRequest &request, const Access &access);
    HttpResponse addEvents(const HttpRequest &request);
    HttpResponse openStream(const HttpRequest &request, const Access &access);
    HttpResponse sessionRoute(const HttpRequest &request);
    HttpResponse categoryRoute(const HttpRequest &request);
    HttpResponse projectRoute(const HttpRequest &request);

    Board &m_board;
    LiveStream &m_stream;
    AccessList m_accessList;
};

} // namespace highraven
