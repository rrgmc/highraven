#pragma once

#include <QByteArray>
#include <QString>

namespace highraven
{

class AppPaths;

// endpoint.json: where the running Watcher listens, for the hook (hook/HandOver.h reads it).
class Endpoint
{
public:
    explicit Endpoint(const AppPaths &paths);

    // What a request must carry. A new one at each start: a program that took the old port cannot
    // use what a hook told it. A hook that read the file just before a start spools its event.
    const QByteArray &token() const { return m_token; }

    // Watcher listens on `port`. Clears the mark of a stop.
    bool announce(quint16 port, QString *error);
    // Watcher no longer listens. `onPurpose` leaves the mark that keeps hooks from starting it
    // again, until it is started some other way.
    bool withdraw(bool onPurpose, QString *error);

    // For the start of Watcher, before anything that takes time: until announce(), the file names
    // no port that another program can have taken since a crash. The mark of a stop stays.
    static bool forgetPort(const AppPaths &paths, QString *error);

private:
    bool write(quint16 port, bool stopped, QString *error) const;

    QString m_file;
    QByteArray m_token;
};

} // namespace highraven
