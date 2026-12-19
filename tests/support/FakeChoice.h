#pragma once

#include "paired/HostPort.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "ui/data/CollectorChoice.h"

#include <QStringList>

namespace highraven::testing
{

// A choice that the test makes, among servers that all have the same key and take the same token.
class FakeChoice : public CollectorChoice
{
public:
    explicit FakeChoice(const QString &address = {}, const QString &token = {},
                        const Fingerprint &key = {})
        : m_client(key), m_token(token)
    {
        m_client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
        if (!address.isEmpty())
            known = {{QStringLiteral("one"), QStringLiteral("Home"), address, true, {}, true}};
    }

    QList<CollectorEntry> collectors() const override { return known; }
    std::optional<CollectorEntry> current() const override
    {
        return known.isEmpty() ? std::nullopt : std::optional(known.at(index));
    }
    bool isAutomatic() const override { return automatic; }
    QString machine() const override { return self; }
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
    std::optional<CollectorEntry> offered() const override
    {
        return offer < 0 ? std::nullopt : std::optional(known.at(offer));
    }
    QString useInstead(const QString &id) override
    {
        offer = -1;
        choose(id);
        automatic = true;
        emit changed();
        return {};
    }
    QString useMain() override
    {
        index = 0;
        automatic = true;
        emit changed();
        emit currentChanged();
        return {};
    }
    QString problem() const override
    {
        return known.isEmpty() ? QStringLiteral("there is none") : QString();
    }
    using CollectorChoice::client;
    PinnedClient *client(const QString &id) override
    {
        for (const CollectorEntry &entry : std::as_const(known)) {
            if (entry.id != id)
                continue;
            const HostPort place = HostPort::parse(entry.address, 1).value_or(HostPort());
            m_client.setAddress(place.host, place.port);
            m_client.setToken(m_token.toUtf8());
            return &m_client;
        }
        return nullptr;
    }
    void setToken(const QString &token) { m_token = token; }

    QString self; // this computer
    QList<CollectorEntry> known;
    qsizetype index = 0;
    qsizetype offer = -1; // none
    bool automatic = true;

private:
    PinnedClient m_client;
    QString m_token;
};

} // namespace highraven::testing
