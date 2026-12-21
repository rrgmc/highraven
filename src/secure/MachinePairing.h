#pragma once

#include "secure/Fingerprint.h"
#include "secure/PairingNumber.h"
#include "secure/SecureRandom.h"

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

struct MachineTokens {
    QByteArray reporter;
    QByteArray ui;
    // Of this machine's collector, for a secondary that the collector's owner allowed. Empty for
    // none (docs/protocol.md, "A secondary's token").
    QByteArray collector{};
};

// The machine's side of one pairing (docs/protocol.md, "Pairing"): what it sends, and what it makes
// of the answers. MachinePairer sends them. Made anew for every try: its random values are of no
// use twice.
class MachinePairing
{
public:
    explicit MachinePairing(const QString &machineName, const RandomSource &random = secureRandom);

    // Whether start() asks for the token of a secondary too, which the collector's owner may give.
    void setAsksSecondary(bool asks) { m_asksSecondary = asks; }

    // The messages, in order. All are for POST /pair.
    QJsonObject start() const;
    // Takes the answer to start(), and the key that the server at the other end has shown. From now
    // on there is a number. Nothing when the answer is malformed, or when there was one before.
    std::optional<QJsonObject> reveal(const QJsonObject &answer, const Fingerprint &server);
    QJsonObject status() const;
    // Asks for the tokens. Only for when the collector has allowed it and the user of this machine
    // has said that the numbers are the same: until then nothing has shown that this is the right
    // collector, and a false one would allow anything.
    QJsonObject collect() const;
    QJsonObject cancel() const;
    // Nothing when they are not both there, and each of its kind, or when the collector's is not.
    static std::optional<MachineTokens> tokensIn(const QJsonObject &answer);

    // Empty before reveal().
    const QString &number() const { return m_number; }
    const QString &collectorName() const { return m_values.collectorName; }

private:
    QJsonObject message(QLatin1StringView step) const;

    PairingValues m_values;
    QByteArray m_proof;
    QString m_id;
    QString m_number;
    bool m_asksSecondary = false;
};

} // namespace highraven
