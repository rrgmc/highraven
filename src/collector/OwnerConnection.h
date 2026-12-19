#pragma once

#include "platform/core/AppPaths.h"
#include "secure/PinnedClient.h"

#include <memory>

namespace highraven
{

// How the collector's own commands speak to the running one: as its owner, one request after the
// other. Needs a QCoreApplication.
class OwnerConnection
{
public:
    explicit OwnerConnection(const AppPaths &paths);

    // Waits for the answer. `status` is 0 when there is none, and then error() says why.
    PinnedAnswer ask(const QByteArray &method, const QByteArray &path,
                     const QJsonObject &body = {});
    QString error() const { return m_error; }
    // "port 47611 of this computer"
    QString place() const;

private:
    QString m_error; // before the client, whose making writes it
    std::unique_ptr<PinnedClient> m_client;
};

} // namespace highraven
