#include "secure/LocalPairing.h"

#include "secure/Hex.h"
#include "secure/PairingNumber.h"
#include "secure/PrivateStore.h"
#include "secure/SecureRandom.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

QString LocalPairing::fileIn(const QString &collectorFolder)
{
    return collectorFolder + "/pairing.json"_L1;
}

QByteArray LocalPairing::ownerToken() const
{
    return "hro_" + secret.toHex();
}

std::optional<LocalPairing> LocalPairing::write(const QString &collectorFolder, quint16 port,
                                                const Fingerprint &fingerprint, QString *error)
{
    const LocalPairing pairing{port, fingerprint, secureRandom(kPairingRandomSize)};
    const QJsonObject json{{"port"_L1, port},
                           {"fingerprint"_L1, fingerprint.toString()},
                           {"secret"_L1, toHex(pairing.secret)}};
    if (!writePrivate(fileIn(collectorFolder), QJsonDocument(json).toJson(), error))
        return std::nullopt;
    return pairing;
}

std::optional<LocalPairing> LocalPairing::read(const QString &collectorFolder, QString *error)
{
    const QString file = fileIn(collectorFolder);
    const std::optional<QByteArray> data = readPrivate(file, error);
    if (!data)
        return std::nullopt;
    const QJsonObject json = QJsonDocument::fromJson(*data).object();
    const int port = json.value("port"_L1).toInt();
    const auto fingerprint = Fingerprint::fromString(json.value("fingerprint"_L1).toString());
    const auto secret = fromHex(json.value("secret"_L1).toString(), kPairingRandomSize);
    if (port < 1 || port > 65535 || !fingerprint || !secret) {
        *error = QStringLiteral("%1 is damaged").arg(file);
        return std::nullopt;
    }
    return LocalPairing{static_cast<quint16>(port), *fingerprint, *secret};
}

} // namespace highraven
