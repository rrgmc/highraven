#pragma once

#include "platform/core/AppPaths.h"
#include "ui/data/CollectorChoice.h"

namespace highraven
{

// The one collector there is until M4, over plain HTTP on this machine. Its address and token come
// from the UI's own config.json:
//
//   {"collector": {"name": "Home", "address": "http://127.0.0.1:47611", "token": "…"}}
//
// or else from the config.json of the collector of the same data folder. Plain HTTP would show the
// token to the network, so any other machine's address is refused.
class LocalCollector : public CollectorChoice
{
    Q_OBJECT

public:
    explicit LocalCollector(const AppPaths &paths, QObject *parent = nullptr);

    QList<CollectorEntry> collectors() const override;
    std::optional<CollectorEntry> current() const override { return m_entry; }
    bool isAutomatic() const override { return m_automatic; }
    void choose(const QString &id) override;
    void chooseAutomatically() override;
    QString problem() const override { return m_problem; }
    void refresh() override;
    void authorise(QNetworkRequest &request) const override;

private:
    struct Found {
        std::optional<CollectorEntry> entry;
        QString token;
        QString problem;
    };
    Found look() const;

    const AppPaths m_paths;
    std::optional<CollectorEntry> m_entry;
    QString m_token;
    QString m_problem;
    bool m_automatic = true;
};

} // namespace highraven
