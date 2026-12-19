#pragma once

#include <QHashFunctions>
#include <QString>

namespace highraven
{

// One process of this computer, told from every other one, also from a later one with the same ID.
struct ProcessIdentity {
    qint64 id = 0;
    QString started; // when, as its system writes it: only compared
    QString place;   // processPlace() of whoever saw it

    friend bool operator==(const ProcessIdentity &, const ProcessIdentity &) = default;
    friend size_t qHash(const ProcessIdentity &process, size_t seed = 0) noexcept
    {
        return qHashMulti(seed, process.id, process.started);
    }
};

// Where process IDs mean something, or empty where that is the whole computer. On Linux it is the
// computer and the container: the same ID is another process elsewhere.
QString processPlace();

enum class ProcessState {
    Running,
    Gone,
    Unknown // another user's, or in another place: not a sign that it is gone
};

// How the process with an ID is now, and when it was started, when it runs.
struct ProcessLook {
    ProcessState state = ProcessState::Unknown;
    QString started = {};
};
ProcessLook lookAtProcess(qint64 id);

// How `process` is now. It is also gone when another one has its ID.
ProcessState stateOf(const ProcessIdentity &process);

} // namespace highraven
