#pragma once

#include "collector/CollectorConfig.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class Machines;

// POST /move, on a collector that took another's place (docs/protocol.md, "A computer moving"): a
// computer of the old primary shows both of its tokens for that one, over the connection that is
// checked by this collector's key, and gets new ones here, without pairing again. It needs no
// token: the old tokens are the proof, and nothing can be guessed without both.
class MoveDesk
{
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    // How long the same key gets the same answer, as `collect` does in pairing.
    static constexpr std::chrono::minutes kSameAnswer{2};
    // The version of moving that this collector speaks.
    static constexpr int kVersion = 1;

    struct Answer {
        int status = 200;
        QJsonObject body;
    };

    explicit MoveDesk(Machines &machines, Clock clock = std::chrono::steady_clock::now);

    // `replaces` is what this collector's config.json says: nothing when it took no other's place,
    // or is a secondary. The database's failures throw StoreError, and nothing has changed then.
    Answer answer(const QJsonObject &message,
                  const std::optional<CollectorConfig::Replaces> &replaces);

private:
    struct Given {
        qint64 position = 0;
        QJsonObject body;
        std::chrono::steady_clock::time_point at;
    };

    Machines &m_machines;
    const Clock m_clock;
    QHash<QByteArray, Given> m_given; // by the computer's key, for kSameAnswer
};

} // namespace highraven
