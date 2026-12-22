#pragma once

#include <QString>

#include <functional>

namespace highraven
{

struct Session;

// How this computer opens a session in its agent's own app (docs/design.md, "Opening a session in
// its own app").
struct OpenPlan {
    QString link; // the best one; empty when there is none that opens here
    QString page; // beside a link to the app: the page, for when the app shows another account
    bool terminal = false; // its terminal can be shown here

    bool hasLink() const { return !link.isEmpty(); }
    bool operator==(const OpenPlan &) const = default;

    // `machine` is what this computer calls itself to a collector. `hasProgram` says whether one is
    // installed for a scheme such as "claude".
    static OpenPlan of(const Session &session, const QString &machine,
                       const std::function<bool(const QString &scheme)> &hasProgram);
};

} // namespace highraven
