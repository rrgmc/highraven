#pragma once

#include "../collector/TestServer.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"

#include <QNetworkRequest>
#include <QStringList>

// For the tests of what the UI knows: a collector in this process, and the choice of it.
namespace highraven::testing
{

// Quick, so that the tests need not wait.
inline LiveStream::Timing quickStream()
{
    LiveStream::Timing timing;
    timing.gather = std::chrono::milliseconds(5);
    return timing;
}

inline CollectorClient::Timing quickClient()
{
    CollectorClient::Timing timing;
    timing.firstRetry = std::chrono::milliseconds(20);
    timing.lastRetry = std::chrono::milliseconds(100);
    return timing;
}

// A choice that the test makes.
class FakeChoice : public CollectorChoice
{
public:
    explicit FakeChoice(const QUrl &address = {}, const QString &token = kToken) : m_token(token)
    {
        if (!address.isEmpty())
            known = {{QStringLiteral("one"), QStringLiteral("Home"), address}};
    }

    QList<CollectorEntry> collectors() const override { return known; }
    std::optional<CollectorEntry> current() const override
    {
        return known.isEmpty() ? std::nullopt : std::optional(known.at(index));
    }
    bool isAutomatic() const override { return automatic; }
    void choose(const QString &id) override
    {
        for (qsizetype i = 0; i < known.size(); ++i) {
            if (known.at(i).id == id)
                index = i;
        }
        automatic = false;
        emit changed();
        emit currentChanged();
    }
    void chooseAutomatically() override
    {
        automatic = true;
        emit changed();
    }
    QString problem() const override
    {
        return known.isEmpty() ? QStringLiteral("there is none") : QString();
    }
    void refresh() override {}
    void authorise(QNetworkRequest &request) const override
    {
        request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
    void setToken(const QString &token) { m_token = token; }

    QList<CollectorEntry> known;
    qsizetype index = 0;
    bool automatic = true;

private:
    QString m_token;
};

// A session as a collector would tell it.
inline Session madeSession(const QString &id, SessionState state = SessionState::Working,
                           const QString &project = QStringLiteral("example/shop"),
                           const QString &machine = QStringLiteral("laptop"))
{
    Session session;
    session.id = id;
    session.agent = QStringLiteral("claude");
    session.machine = machine;
    session.account = QStringLiteral("work");
    session.project = project;
    session.title = QStringLiteral("Session ") + id;
    session.state = state;
    session.startedAt = currentTime() - std::chrono::hours(2);
    session.lastEventAt = session.stateSince = currentTime() - std::chrono::minutes(5);
    return session;
}

} // namespace highraven::testing
