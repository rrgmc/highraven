#pragma once

#include <QByteArray>
#include <QString>

namespace highraven
{

class AppPaths;

// endpoint.json: where the running Reporter listens, for the hook (hook/HandOver.h reads it).
class Endpoint
{
public:
    explicit Endpoint(const AppPaths &paths);

    // What a request must carry. Kept across restarts, so that a hook that read the file just
    // before one still gets through.
    const QByteArray &token() const { return m_token; }

    // Reporter listens on `port`. Clears the mark of a stop.
    bool announce(quint16 port, QString *error);
    // Reporter no longer listens. `onPurpose` leaves the mark that keeps hooks from starting it
    // again, until it is started some other way.
    bool withdraw(bool onPurpose, QString *error);

private:
    bool write(quint16 port, bool stopped, QString *error) const;

    QString m_file;
    QByteArray m_token;
};

} // namespace highraven
