#pragma once

#include "secure/Fingerprint.h"

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven
{

// How Reporter and the UI pair with the collector of their own machine without any step of the
// user: through pairing.json in the collector's folder, which only that user can read. It says
// where the collector listens and which key it has, so nobody can stand in for it, and holds a
// secret that shows the collector that the program asking belongs to the same user.
struct LocalPairing {
    quint16 port = 0;
    Fingerprint fingerprint;
    QByteArray secret; // 32 bytes

    // What a program of the collector's own user shows as its token, to do what only the one at the
    // collector may: open pairing and allow a machine. The collector takes it over loopback only.
    QByteArray ownerToken() const;

    static QString fileIn(const QString &collectorFolder);

    // For the collector, each time it starts to listen: makes a new secret, and writes the file. On
    // failure gives nothing and says why in `error`.
    static std::optional<LocalPairing> write(const QString &collectorFolder, quint16 port,
                                             const Fingerprint &fingerprint, QString *error);
    // For Reporter and the UI. The file stays when the collector stops, so its answer, and not the
    // file, tells whether it runs.
    static std::optional<LocalPairing> read(const QString &collectorFolder, QString *error);
};

} // namespace highraven
