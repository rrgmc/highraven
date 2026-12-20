#pragma once

#include "collector/Collector.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "secure/LocalPairing.h"
#include "secure/PrivateStore.h"
#include "secure/TestServer.h"
#include "support/AwayPort.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <memory>

namespace highraven::testing
{

// A whole collector in this process, with a data folder of its own, on loopback.
class RunningCollector
{
public:
    RunningCollector(const QString &folder, const QString &name) : m_paths(folder), m_name(name)
    {
        start(0);
    }

    // At this port, or a free one, which is another than before.
    void start(quint16 port)
    {
        m_collector.reset();
        if (port == m_port)
            m_away.leave();
        const QJsonObject config{{QStringLiteral("name"), m_name},
                                 {QStringLiteral("listen"), QStringLiteral("127.0.0.1")},
                                 {QStringLiteral("port"), port}};
        QString error;
        if (!writePrivate(m_paths.configFile(App::Collector), QJsonDocument(config).toJson(),
                          &error))
            qFatal("cannot configure a collector: %s", qPrintable(error));
        // Making a key takes a while, and no test here is about it.
        putTestIdentity(m_paths.dataFolder(App::Collector), QStringLiteral("running ") + m_name);
        m_collector = std::make_unique<Collector>(m_paths, Collector::Options());
        if (m_collector->start() != InstanceLock::Result::Taken)
            qFatal("a collector does not start: %s", qPrintable(m_collector->errorString()));
        m_port = m_collector->port();
    }
    void startAgain() { start(m_port); }
    void stop()
    {
        m_collector.reset();
        m_away.take(m_port);
    }

    const AppPaths &paths() const { return m_paths; }
    quint16 port() const { return m_port; }
    Collector *operator->() const { return m_collector.get(); }

private:
    const AppPaths m_paths;
    const QString m_name;
    std::unique_ptr<Collector> m_collector;
    AwayPort m_away;
    quint16 m_port = 0;
};

// Allows the machine that asks, as soon as one does.
inline void allowNext(PairingDesk &desk)
{
    desk.open();
    QObject::connect(&desk, &PairingDesk::changed, &desk, [&desk] {
        const PairingState::Request request = desk.state().request;
        if (!request.id.isEmpty() && !request.isAllowed)
            desk.allow(request.id);
    });
}

} // namespace highraven::testing
