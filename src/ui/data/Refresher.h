#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>

namespace highraven
{

// Says when to ask the collector again for something that it tells to have changed: one request at
// a time, not more than one in a while, and none while nobody looks.
class Refresher : public QObject
{
    Q_OBJECT

public:
    // `load` starts a request, and done() is called when it has ended.
    Refresher(std::function<void()> load, QObject *parent);

    void ask();
    // At once, for something else than before. A request that runs must have been dropped.
    void askNow();
    void done();
    void setActive(bool active);

    static constexpr std::chrono::milliseconds kSpacing{1000};

private:
    void start();

    std::function<void()> m_load;
    QTimer m_later;
    QElapsedTimer m_last;
    bool m_wanted = false;
    bool m_busy = false;
    bool m_active = true;
};

} // namespace highraven
