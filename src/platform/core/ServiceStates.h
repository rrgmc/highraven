#pragma once

#include <QtTypes>

#include <chrono>
#include <functional>
#include <mutex>

namespace highraven
{

// What a service tells the system that runs it, and when (docs/platforms.md, "Windows services").
// Knows no service manager: `send` passes a report on (ServiceRun_windows.cpp). Every function may
// be called from any thread, and the reports leave one after the other.
class ServiceStates
{
public:
    enum class State { Starting, Running, Stopping, Stopped };

    struct Report {
        State state = State::Starting;
        bool takesStop = false;            // only while it runs
        quint32 exitCode = 0;              // once stopped; 0 for a stop that was asked for
        quint32 checkPoint = 0;            // counts up while it starts or stops, else 0
        std::chrono::milliseconds wait{0}; // until the next report, at most
    };
    using Send = std::function<void(const Report &)>;

    // Between two beats, and what each promises for the next one.
    static constexpr std::chrono::seconds kBeatEvery{2};
    static constexpr std::chrono::seconds kPatience{20};
    // After this long the beats end, so that the system sees that it hangs. A start reads the whole
    // log of events.
    static constexpr std::chrono::seconds kLongestStart{600};
    static constexpr std::chrono::seconds kLongestStop{60};

    explicit ServiceStates(Send send) : m_send(std::move(send)) {}

    void starting();
    void running();
    // False when it does not run, or is stopping already: there is nothing more to do.
    bool stopping();
    // The last word: nothing is sent after it.
    void stopped(quint32 exitCode);
    // Every kBeatEvery, from a thread that the work does not hold up.
    void beat();

private:
    void enter(State state, quint32 exitCode = 0);

    const Send m_send;
    std::mutex m_mutex;
    Report m_now;
    bool m_isOver = false;
};

} // namespace highraven
