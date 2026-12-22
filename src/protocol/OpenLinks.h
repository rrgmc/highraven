#pragma once

#include <QJsonObject>
#include <QString>

namespace highraven
{

// Where a session can be opened in its agent's own app or page (docs/design.md, "Opening a session
// in its own app"). Each is empty when there is none. They come from other computers and are opened
// on a click, so fromJson() keeps only the forms that are known: another one could start any
// program of the computer that shows it.
struct OpenLinks {
    QString web;   // https: a page, on any computer or phone
    QString app;   // the agent's app, on any computer that has it
    QString local; // the agent's app, only on the session's own computer
    // It runs in a terminal that its own computer can show. No link: that computer knows which.
    bool terminal = false;

    bool isEmpty() const { return web.isEmpty() && app.isEmpty() && local.isEmpty() && !terminal; }

    QJsonObject toJson() const;
    static OpenLinks fromJson(const QJsonObject &json);
    bool operator==(const OpenLinks &) const = default;
};

} // namespace highraven
