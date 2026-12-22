#pragma once

#include "discovery/DiscoveryMessage.h"

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

#include <chrono>

namespace highraven
{

struct FoundCollector {
    DiscoveryAnswer answer;
    QHostAddress address;

    friend bool operator==(const FoundCollector &, const FoundCollector &) = default;
};

// Asks the local network for collectors, and waits the whole second for every answer, so that the
// fastest one is not taken for the right one.
//
// A collector that is reached in two ways is found twice, with the same fingerprint and two
// addresses. Either may be the one that works, and an answer may lie: the one who connects tries
// each, and checks the key.
class CollectorSeeker : public QObject
{
    Q_OBJECT

public:
    // Of a network where somebody makes up answers.
    static constexpr qsizetype kMost = 64;
    // From one address, so that one computer cannot fill the list. A collector has one port for
    // this, so only test copies would give more than one.
    static constexpr qsizetype kMostOfOne = 8;

    // `port` is the one that collectors listen on for this (AppPaths::ports()).
    explicit CollectorSeeker(quint16 port, QObject *parent = nullptr);

    // Asks once more after it finished, or anew while it runs.
    void start();
    // Ends it without finished().
    void cancel();
    bool isRunning() const { return m_end.isActive(); }

    // For the tests, which must not ask the real network.
    void setTargets(const QHostAddress &from, const QList<QHostAddress> &targets);
    void setWait(std::chrono::milliseconds wait);
    // For when only one can answer.
    void endAtFirstAnswer() { m_isFirstEnough = true; }

signals:
    // At the end of the wait, in the order in which they first answered. `error` says why not even
    // one request could be sent, and is empty when nobody answered.
    void finished(const QList<highraven::FoundCollector> &found, const QString &error);

private:
    bool ask();
    void readAll();
    void end(const QString &error);

    const quint16 m_port;
    QHostAddress m_from{QHostAddress::AnyIPv4};
    QList<QHostAddress> m_targets; // empty for discoveryTargets()
    bool m_isFirstEnough = false;
    QUdpSocket m_socket;
    QTimer m_again;
    QTimer m_end;
    QList<QHostAddress> m_asked;
    QList<FoundCollector> m_found;
};

} // namespace highraven
