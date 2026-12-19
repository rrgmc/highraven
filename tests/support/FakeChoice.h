#pragma once

#include "ui/data/CollectorChoice.h"

#include <QNetworkRequest>
#include <QStringList>

namespace highraven::testing
{

// A choice that the test makes.
class FakeChoice : public CollectorChoice
{
public:
    explicit FakeChoice(const QUrl &address = {}, const QString &token = {}) : m_token(token)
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

} // namespace highraven::testing
