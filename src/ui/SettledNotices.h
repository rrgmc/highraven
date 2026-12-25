#pragma once

#include <QObject>
#include <QTimer>

#include <chrono>

namespace highraven
{

class CollectorData;
class Notices;

// Has a notification taken away once the sessions of the UI say that its matter is settled
// (docs/design.md, "Notifications"). Only what the collector told that the windows show, and only
// while it answers: nothing else knows its sessions. It also says which sessions the user opens,
// whose notifications go then (docs/collector.md, "Handled on one device"), and gives them the
// "Open in Claude" of their session.
class SettledNotices : public QObject
{
    Q_OBJECT

public:
    // Between two looks: a busy session changes all the time.
    static constexpr std::chrono::milliseconds kRest{1000};

    // Both must outlive this.
    SettledNotices(CollectorData &data, Notices &notices, std::chrono::milliseconds rest = kRest,
                   QObject *parent = nullptr);
    ~SettledNotices() override;

private:
    void lookSoon();
    void look();

    CollectorData &m_data;
    Notices &m_notices;
    QTimer m_look;
};

} // namespace highraven
