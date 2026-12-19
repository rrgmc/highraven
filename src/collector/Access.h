#pragma once

#include <QByteArray>
#include <QString>

namespace highraven
{

// What the caller of a request may do. Reporter's token will have the first two, and the UI's all
// three (docs/design.md, "Pairing a machine").
struct Access {
    bool sendEvents = false;
    bool readNotices = false; // GET /notices, and a stream of nothing else
    bool everything = false;  // read and change all the rest

    bool isNone() const { return !sendEvents && !readNotices && !everything; }
};

// Knows the tokens. Until M4 pairs machines there is one, written by hand in the collector's
// config.json, and it may do everything.
class AccessList
{
public:
    explicit AccessList(const QString &token);

    // The one place that decides. Takes the value of the Authorization header: "Bearer <token>".
    Access accessOf(const QByteArray &authorization) const;

private:
    QByteArray m_hash; // of the token; empty when there is none, and then nobody gets in
};

} // namespace highraven
