#pragma once

#include "platform/core/AppPaths.h"

#include <QDateTime>
#include <QString>

namespace highraven
{

// What the collector of this computer is (docs/one-app.md, "One app").
enum class CollectorRole {
    Off,       // the app starts none
    Primary,   // the app starts it, and keeps it running
    Secondary, // the same, and it copies its settings from the primary
};

// The role, as `role` in the collector's own config.json, which the app reads without the
// collector, as it must know it while none runs. "off" is Off, and any other role starts it. A file
// without a role, or no file, is Off until the app's first start writes one (roleFromBefore()); the
// collector itself takes a file without a role for a primary's, so that servers and containers stay
// as they are. A role of a newer app is a primary's, which runs. A file that cannot be read gives
// Off, and says why in `error`.
struct CollectorRoleFile {
    CollectorRole role = CollectorRole::Off;
    bool stated = false; // the file has a role
    QString name;        // the collector's, where the file has one
    QString primary;     // the name of the one that a secondary copies from
    QString primaryId;   // and its fingerprint, as the file has it
    QString error;
};
CollectorRoleFile readCollectorRole(const AppPaths &paths);

enum class RoleWrite {
    Wanted, // Off with no file writes none
    Always, // makes the file, so that the role is stated
};
// Writes the role into the collector's config.json, and leaves the rest of the file as it is, the
// primary of a secondary too. On failure gives false, says why in `error`, and has changed nothing.
bool writeCollectorRole(const AppPaths &paths, CollectorRole role, QString *error,
                        RoleWrite how = RoleWrite::Wanted);

// Makes the collector a secondary of that primary (docs/one-app.md, "Becoming a secondary"): `role`
// and `primary` in config.json, with `other_computers` taken away, as a secondary takes only its
// own computer until it is turned on. When was copied last stays only for the same primary. Leaves
// the rest of the file as it is. On failure gives false, says why in `error`, and has changed
// nothing.
bool writeSecondaryRole(const AppPaths &paths, const QString &primaryName, const QString &primaryId,
                        QString *error);

// Makes a secondary the primary, Make This the Primary (docs/one-app.md, "When the primary is gone
// for good"): `role` "primary", and in place of `primary` and `other_computers`, `replaces` with
// the name and fingerprint of the one it copied from and `since`, for the move of the other
// computers (docs/protocol.md, "A computer moving"), which nothing reads yet. The rules and notices
// that it kept unused, as its primary knew more of them, go, as a primary refuses those. The rest
// stays as it is, the copied tokens for GitHub and GitLab too: a primary needs them. Refused for a
// collector that is not a secondary. On failure gives false, says why in `error`, and has changed
// nothing.
bool writePrimaryRole(const AppPaths &paths, const QDateTime &since, QString *error);

// What this computer's collector was before the one app, as the two apps of 0.4.0 left it.
struct CollectorBefore {
    bool startsAtSignIn = false; // its own app's entry at sign-in is there, and not turned off
    bool runs = false;
    bool service = false; // it is a Windows service
};
// The role that the app's first start gives it (docs/one-app.md, "From the two apps of today"):
// Primary when it started at sign-in or runs, and Off when it is a service, as the service goes on
// by itself, or when it did not start by itself.
CollectorRole roleFromBefore(const CollectorBefore &before);

} // namespace highraven
