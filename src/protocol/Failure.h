#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

namespace highraven
{

// Failure::reason of an account that has used up what its plan allows.
inline constexpr char kFailureLimit[] = "limit";

// Why a turn ended with an error, as far as it is known (docs/protocol.md, "Why a turn failed").
struct Failure {
    // "limit", "too_many", "sign_in", "billing", "server", "model", "too_long", "refused",
    // "max_steps" or "max_tokens". One that only a newer Watcher knows says nothing here.
    QString reason;
    QString limit; // for a limit: "five_hours", "week" or "model_week", when it is known which
    Time until{};  // for a limit: when it is over

    QJsonObject toJson() const;
    static Failure fromJson(const QJsonObject &json);
    bool operator==(const Failure &) const = default;
};

} // namespace highraven
