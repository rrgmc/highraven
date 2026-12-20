#pragma once

#include "paired/CollectorWatch.h"
#include "ui/data/CollectorChoice.h"

namespace highraven
{

// The choice among the collectors that this computer is paired with. A choice by hand is for this
// run of the program: the next one begins with the automatic choice again.
class PairedChoice : public CollectorChoice
{
    Q_OBJECT

public:
    explicit PairedChoice(const AppPaths &paths, const CollectorLink::Timing &timing = {},
                          CollectorWatch::Clock clock = CollectorRanking::Clock::now,
                          QObject *parent = nullptr);

    QList<CollectorEntry> collectors() const override;
    std::optional<CollectorEntry> current() const override;
    bool isAutomatic() const override { return m_watch.isAutomatic(); }
    void choose(const QString &id) override;
    std::optional<CollectorEntry> offered() const override;
    QString useInstead(const QString &id) override;
    QString useMain() override;
    QString problem() const override;
    using CollectorChoice::client;
    PinnedClient *client(const QString &id) override;
    CollectorWatch *watch() override { return &m_watch; }
    QString machine() const override;
    void lookNow() override { m_watch.lookNow(); }
    void setPaused(bool paused) override { m_watch.setPaused(paused); }
    void failed() override;

private:
    CollectorWatch m_watch;
    bool m_wasAnswering = false;
};

} // namespace highraven
