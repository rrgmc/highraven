#include "secure/OwnerClient.h"

#include "secure/LocalPairing.h"
#include "secure/PinnedClient.h"

namespace highraven
{

std::unique_ptr<PinnedClient> ownerClient(const QString &collectorFolder, QString *error)
{
    const auto local = LocalPairing::read(collectorFolder, error);
    if (!local)
        return nullptr;
    auto client = std::make_unique<PinnedClient>(local->fingerprint);
    client->setAddress(QStringLiteral("127.0.0.1"), local->port);
    client->setToken(local->ownerToken());
    return client;
}

} // namespace highraven
