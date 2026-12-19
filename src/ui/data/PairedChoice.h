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
                          QObject *parent = nullptr);

    // For the dialogs that pair, and that order the list.
    CollectorWatch &watch() { return m_watch; }

    QList<CollectorEntry> collectors() const override;
    std::optional<CollectorEntry> current() const override;
    bool isAutomatic() const override { return m_watch.isAutomatic(); }
    void choose(const QString &id) override;
    void chooseAutomatically() override { m_watch.chooseAutomatically(); }
    QString problem() const override;
    using CollectorChoice::client;
    PinnedClient *client(const QString &id) override;
    void lookNow() override { m_watch.lookNow(); }
    void failed() override;

private:
    CollectorWatch m_watch;
    bool m_wasAnswering = false;
};

} // namespace highraven
