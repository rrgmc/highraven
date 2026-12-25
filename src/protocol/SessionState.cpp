#include "protocol/SessionState.h"

#include "protocol/Names.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr NameOf<SessionState> kNames[] = {
    {SessionState::Idle, "idle"_L1},
    {SessionState::Working, "working"_L1},
    {SessionState::NeedsInput, "needs_input"_L1},
    {SessionState::Finished, "finished"_L1},
    {SessionState::Background, "background"_L1},
    {SessionState::Error, "error"_L1},
    {SessionState::Ended, "ended"_L1},
    {SessionState::Unknown, "unknown"_L1},
};

} // namespace

QString toText(SessionState state)
{
    return nameOf(kNames, state);
}

std::optional<SessionState> sessionStateFromText(QStringView text)
{
    return valueOf(kNames, text);
}

} // namespace highraven
